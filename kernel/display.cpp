//
// display.cpp
//
#include "display.h"
#include "../core/pidos.h"
#include <arm_neon.h>
#include <circle/alloc.h>
#include <circle/font.h>
#include <circle/logger.h>
#include <circle/synchronize.h>
#include <circle/timer.h>
#include <circle/util.h>

#define MAXW	2048
#define MAXH	1200

// pictures go from the PC to the screen over three buffers: one is written,
// one is shown, the third holds the newest finished one
struct TPicture { unsigned w, h; u32 Pixels[MAXW * MAXH]; };
static TPicture *s_Picture[3];
static unsigned s_nWrite = 0, s_nRead = 1;
static volatile unsigned s_nReady = 2;		// bit 2: not shown yet
static u32 s_Line[2][1920 + 16] __attribute__ ((aligned (64)));
static u16 s_Left[1920];
static u8 s_Mix[1920];

extern "C" void pidos_picture (const u32 *pPixels, unsigned nPitch, unsigned w, unsigned h)
{
	TPicture *p = s_Picture[s_nWrite];
	if (w > MAXW) w = MAXW;
	if (h > MAXH) h = MAXH;
	p->w = w;
	p->h = h;
	for (unsigned y = 0; y < h; y++) memcpy (p->Pixels + y * w, pPixels + y * nPitch, w * 4);
	s_nWrite = __atomic_exchange_n (&s_nReady, s_nWrite | 4, __ATOMIC_ACQ_REL) & 3;
}

CDisplayPC::CDisplayPC (void)
:	m_nShown (0), m_nMaxUs (0), m_pFrameBuffer (nullptr), m_nWidth (0), m_nHeight (0),
	m_nPicWidth (0), m_nPicHeight (0), m_nPage (0), m_nPages (0)
{
}

bool CDisplayPC::Initialize (void)
{
	for (TPicture *&p : s_Picture) { p = (TPicture *) malloc (sizeof (TPicture)); p->w = p->h = 0; }
	unsigned w = 1280, h = 720;
	{
		CBcmFrameBuffer Probe (0, 0, 32);	// 0: what the monitor runs at
		if (Probe.GetWidth () && Probe.GetHeight ()) { w = Probe.GetWidth (); h = Probe.GetHeight (); }
	}
	m_nWidth = w;
	m_nHeight = h;
	while (m_nWidth > 1920 || m_nHeight > 1200) { m_nWidth /= 2; m_nHeight /= 2; }	// the GPU does the rest
	m_nWidth &= ~3u;
	m_nHeight &= ~1u;
	// the GPU may have too little memory for this: then smaller
	bool bOK = false;
	for (unsigned nTry = 0; nTry < 6 && !bOK; nTry++)
	{
		if (nTry == 2) { m_nWidth = m_nWidth * 2 / 3 & ~3u; m_nHeight = m_nHeight * 2 / 3 & ~1u; }
		if (nTry == 4) { m_nWidth = 640; m_nHeight = 480; }
		m_nPages = nTry & 1 ? 2 : 3;
		m_pFrameBuffer = new CBcmFrameBuffer (m_nWidth, m_nHeight, 32, m_nWidth, m_nHeight * m_nPages);
		bOK =    m_pFrameBuffer->Initialize ()
		      && m_pFrameBuffer->GetWidth () == m_nWidth && m_pFrameBuffer->GetHeight () == m_nHeight
		      && m_pFrameBuffer->GetPitch () >= m_nWidth * 4
		      && m_pFrameBuffer->GetSize () >= m_pFrameBuffer->GetPitch () * m_nHeight * m_nPages;
		if (bOK) break;
		CLogger::Get ()->Write ("display", LogWarning, "no memory for %ux%u, %u pages", m_nWidth, m_nHeight, m_nPages);
		delete m_pFrameBuffer;
		m_pFrameBuffer = nullptr;
	}
	if (!bOK) return false;
	memset ((void *) (uintptr) m_pFrameBuffer->GetBuffer (), 0, (size_t) m_pFrameBuffer->GetPitch () * m_nHeight * m_nPages);
	m_nPicHeight = m_nHeight;
	m_nPicWidth = m_nHeight * 4 / 3 & ~3u;
	if (m_nPicWidth > m_nWidth) { m_nPicWidth = m_nWidth & ~3u; m_nPicHeight = m_nPicWidth * 3 / 4; }
	CLogger::Get ()->Write ("display", LogNotice, "monitor %ux%u, screen %ux%u x %u, picture %ux%u", w, h, m_nWidth, m_nHeight, m_nPages, m_nPicWidth, m_nPicHeight);
	return true;
}

// one line of the PC, stretched; soft edges only where pixels meet
static void ScaleLine (u32 *pDest, const u32 *pSource, unsigned n)
{
	for (unsigned x = 0; x < n; x++)
	{
		u32 a = pSource[s_Left[x]], b = pSource[s_Left[x] + 1], m = s_Mix[x];
		u32 rb = a & 0xFF00FF, g = a & 0x00FF00;
		rb += ((b & 0xFF00FF) - rb) * m >> 8;
		g += ((b & 0x00FF00) - g) * m >> 8;
		pDest[x] = (rb & 0xFF00FF) | (g & 0x00FF00);
	}
}

static void MixLines (u32 *pDest, const u32 *a, const u32 *b, unsigned m, unsigned n)
{
	if (m == 0) b = a;
	uint8x8_t ma = vdup_n_u8 (255 - m), mb = vdup_n_u8 (m);
	for (unsigned x = 0; x < n; x += 4)
	{
		uint8x16_t va = vreinterpretq_u8_u32 (vld1q_u32 (a + x)), vb = vreinterpretq_u8_u32 (vld1q_u32 (b + x));
		uint16x8_t l = vmlal_u8 (vmull_u8 (vget_low_u8 (va), ma), vget_low_u8 (vb), mb);
		uint16x8_t h = vmlal_u8 (vmull_u8 (vget_high_u8 (va), ma), vget_high_u8 (vb), mb);
		vst1q_u32 (pDest + x, vreinterpretq_u32_u8 (vcombine_u8 (vrshrn_n_u16 (l, 8), vrshrn_n_u16 (h, 8))));
	}
}

// place of output pixel i (of nOut) in nIn pixels: 24.8, with steep edges
static void Place (unsigned i, unsigned nIn, unsigned nOut, unsigned *pLeft, unsigned *pMix)
{
	int p = (int) (((2 * (u64) i + 1) * nIn * 256) / (2 * nOut)) - 128;
	if (p < 0) p = 0;
	unsigned nLeft = p >> 8;
	int m = p & 255;
	if (nOut > nIn) m = (m - 128) * (int) nOut / (int) nIn + 128;	// sharper the more it grows
	if (m < 0) m = 0;
	if (m > 255) m = 255;
	if (nLeft >= nIn - 1) { nLeft = nIn - 1; m = 0; }
	*pLeft = nLeft;
	*pMix = m;
}

void CDisplayPC::Draw (const u32 *pPixels, unsigned nPitch, unsigned w, unsigned h)
{
	static unsigned s_nMapW;
	if (w != s_nMapW)
	{
		for (unsigned x = 0; x < m_nPicWidth; x++)
		{
			unsigned l, m;
			Place (x, w, m_nPicWidth, &l, &m);
			s_Left[x] = l == w - 1 && w > 1 ? l - 1 : l;
			s_Mix[x] = l == w - 1 && w > 1 ? 255 : m;
		}
		s_nMapW = w;
	}
	m_nPage = (m_nPage + 1) % m_nPages;
	unsigned nPitchOut = m_pFrameBuffer->GetPitch ();
	u8 *pDest = (u8 *) (uintptr) m_pFrameBuffer->GetBuffer ()
		  + (size_t) (m_nPage * m_nHeight + (m_nHeight - m_nPicHeight) / 2) * nPitchOut
		  + ((m_nWidth - m_nPicWidth) / 2 & ~3u) * 4;
	int Have[2] = { -1, -1 };
	for (unsigned y = 0; y < m_nPicHeight; y++, pDest += nPitchOut)
	{
		unsigned l, m;
		Place (y, h, m_nPicHeight, &l, &m);
		unsigned l2 = l + 1 < h ? l + 1 : l;
		if (Have[l & 1] != (int) l) { ScaleLine (s_Line[l & 1], pPixels + l * nPitch, m_nPicWidth); Have[l & 1] = l; }
		if (m && Have[l2 & 1] != (int) l2) { ScaleLine (s_Line[l2 & 1], pPixels + l2 * nPitch, m_nPicWidth); Have[l2 & 1] = l2; }
		MixLines ((u32 *) pDest, s_Line[l & 1], s_Line[l2 & 1], m, m_nPicWidth);
	}
	DataSyncBarrier ();
	m_pFrameBuffer->SetVirtualOffset (0, m_nPage * m_nHeight);
}

void CDisplayPC::Update (void)
{
	if (!(s_nReady & 4)) return;
	s_nRead = __atomic_exchange_n (&s_nReady, s_nRead, __ATOMIC_ACQ_REL) & 3;
	unsigned t = CTimer::GetClockTicks ();
	const TPicture *p = s_Picture[s_nRead];
	if (p->w && p->h) Draw (p->Pixels, p->w, p->w, p->h);
	t = CTimer::GetClockTicks () - t;
	if (t > m_nMaxUs) m_nMaxUs = t;
	m_nShown++;
}

// 80 x 25 characters, Circle's 8x16 font (Latin-1), UTF-8 umlauts
void CDisplayPC::Text (const char *pTitle, const char *pText)
{
	if (!m_pFrameBuffer) return;
	static u32 Pixels[640 * 400];
	for (u32 &p : Pixels) p = 0x0000A8;
	auto Line = [&] (const char *p, unsigned x0, unsigned y, u32 nColor) -> const char *
	{
		unsigned x = x0;
		for (; *p && *p != '\n'; p++)
		{
			u8 c = *p;
			if (c == 0xC3 && p[1]) c = (u8) *++p + 0x40;
			if (c == ' ') { x++; continue; }
			if (x >= 78 || c < Font8x16.first_char || c > Font8x16.last_char) continue;
			const u8 *g = (const u8 *) Font8x16.data + (c - Font8x16.first_char) * 16;
			for (unsigned r = 0; r < 16; r++)
				for (unsigned b = 0; b < 8; b++)
					if (g[r] & 0x80 >> b) Pixels[(y * 16 + r) * 640 + x * 8 + b] = nColor;
			x++;
		}
		return *p ? p + 1 : p;
	};
	Line (pTitle, 4, 3, 0xFFA000);
	for (unsigned y = 6; y < 24 && *pText; y++) pText = Line (pText, 4, y, 0xFFFFFF);
	for (unsigned i = 0; i < m_nPages; i++) Draw (Pixels, 640, 640, 400);
}
