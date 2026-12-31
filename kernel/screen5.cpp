//
// screen5.cpp
//
#if RASPPI >= 5
#include "screen5.h"
#include "pi5tree.h"
#include "hvs6.h"
#include <circle/alloc.h>
#include <circle/bcmframebuffer.h>
#include <circle/bcmpropertytags.h>
#include <circle/devicetreeblob.h>
#include <circle/logger.h>
#include <circle/machineinfo.h>
#include <circle/memio.h>
#include <circle/memory.h>
#include <circle/synchronize.h>
#include <circle/timer.h>
#include <circle/util.h>

static const char From[] = "screen";

#define PAGES_AT	0x3C000000UL		// above it nothing is Circle's (patches/circle/0016), and it is write-combining
#define LISTS_AT	0x400			// words; the firmware uses the first 32
#define LIST_STEP	32
#define KERNEL_AT	(LISTS_AT + 4 * LIST_STEP)

static u32 Reg (u32 n) { return read32 (HVS6_BASE + n); }
static void SetReg (u32 n, u32 v) { write32 (HVS6_BASE + n, v); }

// this memory now and then gives another word: read until two agree
static u32 ListWord (unsigned n)
{
	u32 a = Reg (HVS6_LISTS + n * 4);
	for (unsigned i = 0; i < 8; i++)
	{
		u32 b = Reg (HVS6_LISTS + n * 4);
		if (a == b) break;
		a = b;
	}
	return a;
}

bool CScreen5::Find (void)
{
	CLogger *pLog = CLogger::Get ();
	pi5_fb F;
	const CDeviceTreeBlob *pTree = CMachineInfo::Get ()->GetDTB ();
	bool bTree = pTree && dt_framebuffer (pTree->GetBlob (), &F);
	if (bTree)
	{
		pLog->Write (From, LogNotice, "firmware's picture: %ux%u, %d bytes, at %lx", F.w, F.h, F.bytes, F.base);
		m_nSignalW = F.w;
		m_nSignalH = F.h;
		if (F.base >= PAGES_AT)			// below that it would be in Circle's memory
		{
			m_nFirmware = F.base;
			m_nFirmwarePitch = F.pitch;
			m_nFirmwareBytes = F.bytes;
		}
	}
	else
	{
		static CBcmFrameBuffer *s_pMailbox = new CBcmFrameBuffer (0, 0, 32);	// as Circle does it
		if (s_pMailbox->Initialize () && s_pMailbox->GetPitch () >= s_pMailbox->GetWidth () * 2)
		{
			m_nSignalW = s_pMailbox->GetWidth ();
			m_nSignalH = s_pMailbox->GetHeight ();
			m_nFirmware = s_pMailbox->GetBuffer ();
			m_nFirmwarePitch = s_pMailbox->GetPitch ();
			m_nFirmwareBytes = m_nFirmwarePitch >= m_nSignalW * 4 ? 4 : 2;	// it may say 32 bit and give 16
			pLog->Write (From, LogNotice, "picture from the mailbox: %ux%u, %u bytes, at %lx", m_nSignalW, m_nSignalH, m_nFirmwareBytes, m_nFirmware);
		}
	}

	int nVersion = Reg (0) & 0xFF;
	if (nVersion != HVS6_VERSION_C && nVersion != HVS6_VERSION_D)
	{
		pLog->Write (From, LogWarning, "unknown picture unit %02x", nVersion);
		return m_nFirmware != 0;
	}
	int d = nVersion == HVS6_VERSION_D, nBest = -1;
	for (int n = 1; n >= 0; n--)			// the socket beside the power supply is the first
	{
		u32 nControl = Reg (hvs6_ctrl0 (d, n)), nList = Reg (hvs6_now (d, n)) & 0xFFF, List[8];
		if (!(nControl & 0x80000000) || nList > 4096 - 8) continue;
		for (unsigned i = 0; i < 8; i++) List[i] = ListWord (nList + i);
		u64 nShows = hvs6_shows (List);
		pLog->Write (From, LogNotice, "output %d: %ux%u, list %u shows %lx", n, (nControl >> 16 & 0x1FFF) + 1, (nControl & 0x1FFF) + 1, nList, nShows);
		// the one with the firmware's picture, else the first one that runs
		if (nBest < 0 || (m_nFirmware && nShows == m_nFirmware) || !m_nFirmware) nBest = n;
	}
	if (nBest >= 0)
	{
		u32 nControl = Reg (hvs6_ctrl0 (d, nBest));
		m_nOutput = nBest;
		m_nVersion = nVersion;
		m_nLineReg = HVS6_BASE + hvs6_status (d, nBest);
		if ((nControl >> 16 & 0x1FFF) + 1 >= 320 && (nControl & 0x1FFF) + 1 >= 200)
		{
			unsigned w = (nControl >> 16 & 0x1FFF) + 1, h = (nControl & 0x1FFF) + 1;
			if (m_nFirmware && (w != m_nSignalW || h != m_nSignalH) && w * h < m_nSignalW * m_nSignalH) m_nVersion = 0;	// not what we think it is
			else { m_nSignalW = w; m_nSignalH = h; }
		}
		else m_nVersion = 0;
	}
	pLog->Write (From, LogNotice, "picture unit %02x, output %d, signal %ux%u", nVersion, nBest, m_nSignalW, m_nSignalH);
	return m_nSignalW && (m_nFirmware || m_nVersion);
}

bool CScreen5::Open (unsigned w, unsigned h, unsigned nPages)
{
	m_nWidth = w;
	m_nHeight = h;
	m_nPages = nPages > 4 ? 4 : nPages;
	m_nPitch = (w * 4 + 63) & ~63u;
	size_t nSize = (size_t) m_nPitch * h * m_nPages;

	u64 nEnd = 0;					// of the memory that is ours, below 1 GB
	CBcmPropertyTags Tags;
	TPropertyTagMemory Memory;
	if (Tags.GetTag (PROPTAG_GET_ARM_MEMORY, &Memory, sizeof Memory)) nEnd = (u64) Memory.nBaseAddress + Memory.nSize;
	if (m_nFirmware && m_nFirmware < nEnd) nEnd = m_nFirmware;
	if (m_nVersion && PAGES_AT + nSize <= nEnd)
	{
		m_nMemory = PAGES_AT;
		CleanAndInvalidateDataCacheRange (m_nMemory, nSize);
		memset ((void *) m_nMemory, 0, nSize);
		DataSyncBarrier ();
		if (UseLists ()) return true;
	}
	else CLogger::Get ()->Write (From, LogWarning, "no pages: version %02x, %lu KB, memory up to %lx", m_nVersion, nSize / 1024, nEnd);
	if (!m_nFirmware) return false;
	u8 *p = (u8 *) CMemorySystem::HeapAllocate (nSize + 64, HEAP_ANY);
	if (!p) return false;
	m_nMemory = ((uintptr) p + 63) & ~63ul;
	memset ((void *) m_nMemory, 0, nSize);
	CLogger::Get ()->Write (From, LogNotice, "pages are copied into the firmware's picture");
	return true;
}

// one list for each page; showing a page is then one register
bool CScreen5::UseLists (void)
{
	const int d = m_nVersion == HVS6_VERSION_D;
	const u32 nNext = hvs6_next (d, m_nOutput), nNow = hvs6_now (d, m_nOutput), nBefore = Reg (nNow) & 0xFFF;

	for (unsigned i = 0; i < HVS6_KERNEL; i++) SetReg (HVS6_LISTS + (KERNEL_AT + i) * 4, hvs6_kernel[i]);
	for (unsigned n = 0; n < m_nPages; n++)
	{
		u32 List[HVS6_WORDS];
		unsigned k = hvs6_list (List, d, m_nMemory + (u64) n * m_nHeight * m_nPitch, m_nPitch, m_nWidth, m_nHeight, m_nSignalW, m_nSignalH, KERNEL_AT);
		while (k--) SetReg (HVS6_LISTS + (LISTS_AT + n * LIST_STEP + k) * 4, List[k]);	// the first word last
	}
	DataSyncBarrier ();
	SetReg (hvs6_bgnd (d, m_nOutput), 0);
	if (d) SetReg (hvs6_bgnd (d, m_nOutput) + 4, 0);
	SetReg (hvs6_ctrl1 (d, m_nOutput), Reg (hvs6_ctrl1 (d, m_nOutput)) | 1 << 8);
	SetReg (nNext, LISTS_AT);
	u64 nEnd = CTimer::GetClockTicks64 () + 200000;	// at 24 Hz too it takes it by then
	while ((Reg (nNow) & 0xFFF) != LISTS_AT && CTimer::GetClockTicks64 () < nEnd) ;
	m_bLists = (Reg (nNow) & 0xFFF) == LISTS_AT;
	CLogger::Get ()->Write (From, m_bLists ? LogNotice : LogWarning, "list %u -> %u: %s", nBefore, LISTS_AT, m_bLists ? "taken" : "NOT taken");
	if (!m_bLists) SetReg (nNext, nBefore);
	return m_bLists;
}

void CScreen5::SetVirtualOffset (unsigned, unsigned y)
{
	m_nShown = y / m_nHeight;
	if (m_bLists)
	{
		DataSyncBarrier ();
		SetReg (hvs6_next (m_nVersion == HVS6_VERSION_D, m_nOutput), LISTS_AT + m_nShown * LIST_STEP);
	}
	else Copy (m_nShown, 0, m_nHeight);
}

void CScreen5::Written (unsigned nPage, unsigned y0, unsigned y1)
{
	if (m_bLists) DataSyncBarrier ();
	else if (nPage == m_nShown) Copy (nPage, y0, y1);
}

// the firmware's picture may be larger, by a whole number
void CScreen5::Copy (unsigned nPage, unsigned y0, unsigned y1)
{
	unsigned z = m_nSignalW / m_nWidth;
	if (!m_nFirmware || !z) return;
	if (y1 > m_nHeight) y1 = m_nHeight;
	static u32 s_Line[4096] __attribute__ ((aligned (64)));
	for (unsigned y = y0; y < y1; y++)
	{
		const u32 *s = (const u32 *) (m_nMemory + (u64) (nPage * m_nHeight + y) * m_nPitch);
		unsigned n = m_nWidth * z;
		if (m_nFirmwareBytes == 2)
		{
			u16 *t = (u16 *) s_Line;
			if (z == 1) for (unsigned x = 0; x < n; x++) { u32 p = s[x]; t[x] = (p >> 8 & 0xF800) | (p >> 5 & 0x7E0) | (p >> 3 & 0x1F); }
			else for (unsigned x = 0; x < n; x++) { u32 p = s[x / z]; t[x] = (p >> 8 & 0xF800) | (p >> 5 & 0x7E0) | (p >> 3 & 0x1F); }
		}
		else if (z > 1) for (unsigned x = 0; x < n; x++) s_Line[x] = s[x / z];
		const void *pFrom = m_nFirmwareBytes == 4 && z == 1 ? (const void *) s : s_Line;
		for (unsigned i = 0; i < z && y * z + i < m_nSignalH; i++)
			memcpy ((void *) (m_nFirmware + (u64) (y * z + i) * m_nFirmwarePitch), pFrom, n * m_nFirmwareBytes);
	}
	DataSyncBarrier ();
}

#endif
