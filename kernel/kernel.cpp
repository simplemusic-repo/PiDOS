//
// kernel.cpp
//
#include "kernel.h"
#include "profile.h"
#include "storage.h"
#include "threads.h"
#include "shot.h"
#include "btport.h"
#include "pi5.h"
#include "guard5.h"
#include <circle/synchronize.h>
#include <circle/memorymap.h>
#include "net/wlan.h"
#include "midi.h"
#include "net/update.h"
extern "C" void net_files_idle (void);
#include "../core/pad.h"
#include "../core/pidos.h"
#include "../core/menu.h"
#include "../core/hdmi.h"
#include <circle/bcm2835.h>
#include <circle/memio.h>
#include <circle/alloc.h>
#include <circle/machineinfo.h>
#include <circle/memory.h>
#include <circle/startup.h>
#include <circle/string.h>
#include <circle/synchronize.h>
#include <circle/util.h>
#include <fatfs/ff.h>
#include <fatfs/diskio.h>
extern "C" void core_save (void);

static const char From[] = "kernel";
CKernel *CKernel::s_pThis = nullptr;
void FilesSync (void);
void PadsUpdate (CDeviceNameService &rNames);
void GpioJoyUpdate (void);

extern "C" volatile int pcnet_lan;		// net/pcnet.c

// a message from the PC, shown by core 0
static char s_Title[128], s_Text[1024];
static volatile bool s_bMessage;
static volatile bool s_bFatal, s_bOff;

CKernel::CKernel (void)
:	CMultiCoreSupport (CMemorySystem::Get ()),
	m_CPUThrottle (CPUSpeedMaximum),
	m_Timer (&m_Interrupt),
	m_LogBuffer (&m_Serial),
	m_Logger (m_Options.GetLogLevel (), &m_Timer),
	m_USBHCI (&m_Interrupt, &m_Timer, TRUE),
	m_EMMC (&m_Interrupt, &m_Timer, &m_ActLED),
	m_bUSB (false),
	m_pKeyboards {},
	m_pMouse (nullptr)
{
	s_pThis = this;
}

void CKernel::Message (const char *pTitle, const char *pText)
{
	m_Logger.Write (From, LogNotice, "%s: %s", pTitle, pText);
	m_Display.Text (pTitle, pText);
}

// start and errors can be read on the screen, without a serial cable
void CKernel::ShowLog (const char *pTitle)
{
	static char Text[2048];
	m_LogBuffer.GetTail (Text, sizeof Text, 18);
	m_Display.Text (pTitle, Text);
}

void CKernel::Panic (void)
{
#if RASPPI >= 5
	char Guard[420];
	strcpy (Guard, "guard: ");
	if (GuardReport (Guard + 7, sizeof Guard - 8)) { strcat (Guard, "\n"); s_pThis->m_LogBuffer.Write (Guard, strlen (Guard)); }
#endif
	s_pThis->ShowLog (options.language ? "PiDOS " PIDOS_VERSION " - ERROR, please take a photo of this screen" : "PiDOS " PIDOS_VERSION " - FEHLER, bitte diesen Bildschirm fotografieren");
}

extern "C" int pidos_pi_speed, pidos_ram_max;	// core/settings.c

boolean CKernel::Initialize (void)
{
	m_Serial.Initialize (115200);
	if (!m_Logger.Initialize (&m_LogBuffer)) return FALSE;
	if (!m_Interrupt.Initialize ()) return FALSE;
	if (!m_Timer.Initialize ()) return FALSE;
	m_Logger.Write (From, LogNotice, "PiDOS " PIDOS_VERSION ", built " __DATE__ " " __TIME__ ", %s",
			CMachineInfo::Get ()->GetMachineName ());
	m_Logger.Write (From, LogNotice, "memory %lu MB, free %lu MB", CMemorySystem::Get ()->GetMemSize () / 0x100000, CMemorySystem::Get ()->GetHeapFreeSpace (HEAP_ANY) / 0x100000);
	if (!m_Display.Initialize ())
	{
		m_Logger.Write (From, LogError, "no screen");
#if RASPPI >= 5
		// a card that has only been updated: the picture may need what is missing in config.txt
		Pi5CardPower ();
		if (m_EMMC.Initialize () && StorageInit (&m_EMMC, m_EMMC.GetSize (), nullptr) && StorageConfig ()) { StorageClose (); reboot (); }
#endif
		m_ActLED.Blink (1000);
		return FALSE;
	}
	m_Logger.RegisterPanicHandler (Panic);
#if RASPPI == 3
	pidos_pi_speed = 33;
	pidos_ram_max = 128 * 1024;
	if (CMemorySystem::Get ()->GetMemSize () < 700 * 0x100000ul)
	{
		Message ("Error / Fehler", "PiDOS needs a Raspberry Pi with 1 GB of memory.\nThis one has 512 MB.\n\n"
			 "PiDOS braucht einen Raspberry Pi mit 1 GB Speicher.\nDieser hat 512 MB.");
		for (;;) asm volatile ("wfi");
	}
#endif
	m_Display.Splash ();
	m_Timer.RegisterPeriodicHandler ([] (void) { s_pThis->m_Display.Blink (); });
	return TRUE;
}

// ---------------- what the core asks for ----------------

extern "C" void pidos_log (const char *pFormat, ...)
{
	va_list Args;
	va_start (Args, pFormat);
	CString Text;
	Text.FormatV (pFormat, Args);
	va_end (Args);
	CLogger::Get ()->Write ("pc", LogNotice, "%s", (const char *) Text);
}

extern "C" void pidos_message (int nFatal, const char *pTitle, const char *pText)
{
	while (s_bMessage) pidos_yield ();
	strncpy (s_Title, pTitle, sizeof s_Title - 1);
	strncpy (s_Text, pText, sizeof s_Text - 1);
	if (nFatal) s_bFatal = true;
	DataSyncBarrier ();
	s_bMessage = true;
}

extern "C" void pidos_power_off (void) { s_bOff = true; }

extern "C" void *pidos_malloc (size_t n)
{
	if (n >= 0x100000) CLogger::Get ()->Write (From, LogDebug, "memory: %lu KB of %lu KB", n / 1024, CMemorySystem::Get ()->GetHeapFreeSpace (HEAP_ANY) / 1024);
	void *p = n > 0x40000 ? CMemorySystem::HeapAllocate (n, HEAP_ANY) : malloc (n);
	if (!p) CLogger::Get ()->Write (From, LogError, "out of memory (%lu)", n);
	return p;
}

extern "C" void pidos_mfree (void *p) { free (p); }

extern "C" size_t pidos_mem_left (size_t n) { return CMemorySystem::GetHeapRoom (n + 64); }

// all normal memory may be executed (patches/circle); Circle clears nothing
extern "C" void *pidos_alloc (size_t n, int)
{
	u8 *p = (u8 *) pidos_malloc (n + 4096);
	if (!p) return nullptr;
	memset (p, 0, n + 4096);
	u8 *pAligned = (u8 *) (((uintptr) p + 4096) & ~4095ul);
	((void **) pAligned)[-1] = p;
	return pAligned;
}

extern "C" void pidos_free (void *p, size_t) { if (p) free (((void **) p)[-1]); }

static volatile bool s_bRunning;

// ---------------- keyboard and mouse ----------------

// USB usage -> scan code set 1, 0x100: with E0
static const u16 s_Scan[0x66] =
{
	0, 0, 0, 0, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26,	// A..L
	0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C,	// M..Z
	0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B,				// 1..0
	0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29,	// Enter..`
	0x33, 0x34, 0x35, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44,	// ,..F10
	0x57, 0x58, 0x137, 0x46, 0x145, 0x152, 0x147, 0x149, 0x153, 0x14F, 0x151,		// F11..PgDn
	0x14D, 0x14B, 0x150, 0x148, 0x45, 0x135, 0x37, 0x4A, 0x4E, 0x11C,			// Right..Enter
	0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49, 0x52, 0x53, 0x56, 0x15D		// 1..Menu
};
static const u16 s_Modifier[8] = { 0x1D, 0x2A, 0x38, 0x15B, 0x11D, 0x36, 0x138, 0x15C };

struct TKey { u16 nScan; bool bDown; };
static TKey s_Keys[128];
static volatile unsigned s_nKeyIn, s_nKeyOut;
static volatile int s_nMouseX, s_nMouseY, s_nMouseZ, s_nMouseButtons;
static volatile bool s_bMouse;

static void PushKey (u16 nScan, bool bDown)
{
	unsigned n = (s_nKeyIn + 1) % 128;
	if (nScan == 0 || n == s_nKeyOut) return;
	s_Keys[s_nKeyIn] = { nScan, bDown };
	DataMemBarrier ();
	s_nKeyIn = n;
}

static bool Contains (const u8 *p, u8 c)
{
	for (unsigned i = 0; i < 6; i++) if (p[i] == c) return true;
	return false;
}

// several keyboards at once: a mouse with keys of its own is one as well, and may come first
static struct { u8 Modifiers, Keys[6]; } s_Held[CKernel::Keyboards];

static bool Held (u8 c, unsigned nBut)
{
	for (unsigned k = 0; k < CKernel::Keyboards; k++) if (k != nBut && Contains (s_Held[k].Keys, c)) return true;
	return false;
}

void CKernel::KeyStatus (unsigned char ucModifiers, const unsigned char RawKeys[6], void *pArg)
{
	unsigned n = (unsigned) (uintptr) pArg;
	u8 *pLast = s_Held[n].Keys, Others = 0;
	for (unsigned k = 0; k < Keyboards; k++) if (k != n) Others |= s_Held[k].Modifiers;
	for (unsigned i = 0; i < 8; i++)
		if ((ucModifiers ^ s_Held[n].Modifiers) & ~Others & 1 << i) PushKey (s_Modifier[i], ucModifiers >> i & 1);
	s_Held[n].Modifiers = ucModifiers;
	if (RawKeys[0] >= 1 && RawKeys[0] <= 3) return;		// too many keys: no information
	for (unsigned i = 0; i < 6; i++)
	{
		u8 c = pLast[i];
		if (c >= 4 && c < 0x66 && !Contains (RawKeys, c) && !Held (c, n)) PushKey (s_Scan[c], false);
		c = RawKeys[i];
		if (c >= 4 && c < 0x66 && !Contains (pLast, c) && !Held (c, n)) PushKey (s_Scan[c], true);
	}
	memcpy (pLast, RawKeys, 6);
}

void CKernel::KeyboardRemoved (CDevice *, void *pContext)
{
	static const u8 None[6] = { 0 };
	s_pThis->m_pKeyboards[(uintptr) pContext] = nullptr;
	EnterCritical (IRQ_LEVEL);
	KeyStatus (0, None, pContext);
	LeaveCritical ();
}

void CKernel::MouseStatus (unsigned nButtons, int dx, int dy, int nWheel)
{
	s_nMouseX = s_nMouseX + dx;
	s_nMouseY = s_nMouseY + dy;
	s_nMouseZ = s_nMouseZ + nWheel;
	s_nMouseButtons = nButtons & 7;			// left, right, middle: as 86Box has them
	s_bMouse = true;
}

void CKernel::MouseRemoved (CDevice *, void *) { s_pThis->m_pMouse = nullptr; }

// What goes on while USB waits for its devices at the start: the PC runs already, its
// picture is shown, and the keyboard is there as soon as it is found, not after the last
// device. Only this: the controllers and a sound card may be half set up at this moment.
void CKernel::WhileUSBStarts (void)
{
	s_pThis->UpdateKeyboards ();
	s_pThis->UpdateKeys ();
	s_pThis->m_Display.SetShape (options.shape, options.border);
	if (s_bRunning && !menu_is_open () && !s_bMessage && !s_bFatal) s_pThis->m_Display.Update ();
}

void CKernel::UpdateInput (void)
{
	if (!m_bUSB) return;
	m_USBHCI.UpdatePlugAndPlay ();
	UpdateKeyboards ();
	PadsUpdate (m_DeviceNameService);
	GpioJoyUpdate ();
	UpdateKeys ();
}

void CKernel::UpdateKeyboards (void)
{
	static const char Names[Keyboards][6] = { "ukbd1", "ukbd2", "ukbd3", "ukbd4", "ukbd5", "ukbd6" };
	for (uintptr i = 0; i < Keyboards; i++)
	{
		if (m_pKeyboards[i]) continue;
		CUSBKeyboardDevice *p = (CUSBKeyboardDevice *) m_DeviceNameService.GetDevice (Names[i], FALSE);
		if (!p) continue;
		m_pKeyboards[i] = p;
		p->RegisterRemovedHandler (KeyboardRemoved, (void *) i);
		p->RegisterKeyStatusHandlerRaw (KeyStatus, FALSE, (void *) i);
		m_Logger.Write (From, LogNotice, "keyboard %u found", (unsigned) i + 1);
	}
	if (!m_pMouse)
	{
		CMouseDevice *p = (CMouseDevice *) m_DeviceNameService.GetDevice ("mouse1", FALSE);
		if (p)
		{
			m_pMouse = p;
			p->RegisterRemovedHandler (MouseRemoved);
			p->RegisterStatusHandler (MouseStatus);
			m_Logger.Write (From, LogNotice, "mouse found");
		}
	}
}

void CKernel::UpdateKeys (void)
{
	static unsigned nRepeat, nRepeatAt;
	while (s_nKeyOut != s_nKeyIn)
	{
		TKey K = s_Keys[s_nKeyOut];
		DataMemBarrier ();
		s_nKeyOut = (s_nKeyOut + 1) % 128;
		if (!s_bRunning) continue;
		// Print: a screenshot; with Ctrl, Alt or Shift it goes to the PC
		static u8 s_ucHeld;
		static bool s_bPrint;
		static const u16 Held[6] = { 0x1D, 0x11D, 0x38, 0x138, 0x2A, 0x36 };
		for (unsigned i = 0; i < 6; i++) if (K.nScan == Held[i]) s_ucHeld = K.bDown ? s_ucHeld | 1 << i : s_ucHeld & ~(1 << i);
		if (K.nScan == 0x137 && (K.bDown ? options.hotkeys && !s_ucHeld : s_bPrint))
		{
			if (K.bDown && !s_bPrint) ShotTake (m_Display);
			s_bPrint = K.bDown;
			continue;
		}
		if (!menu_key (K.bDown, K.nScan)) keyboard_input (K.bDown, K.nScan);
		if (K.bDown) { nRepeat = K.nScan; nRepeatAt = CTimer::GetClockTicks () + 400000; }
		else if (K.nScan == nRepeat) nRepeat = 0;
	}
	// the PC repeats its keys itself, the menu needs help
	if (nRepeat >= 0x147 && menu_is_open () && (int) (CTimer::GetClockTicks () - nRepeatAt) >= 0)
	{
		nRepeatAt = CTimer::GetClockTicks () + 40000;
		menu_key (1, nRepeat);
	}
	if (s_bMouse)
	{
		EnterCritical (IRQ_LEVEL);
		int x = s_nMouseX, y = s_nMouseY, z = s_nMouseZ, b = s_nMouseButtons;
		s_nMouseX = s_nMouseY = s_nMouseZ = 0;
		s_bMouse = false;
		LeaveCritical ();
		if (s_bRunning && !menu_is_open ()) pidos_mouse (x, y, z, b);
	}
}

// ---------------- start ----------------

void CKernel::Run (unsigned nCore) { ThreadsRun (nCore); }

void CKernel::Info (char *pText, unsigned nSize)
{
	CString Text;
	Text.Format ("%s  %u MHz  %u C  PC %d %%  Pi %d %%", CMachineInfo::Get ()->GetMachineName (),
		     m_CPUThrottle.GetClockRate () / 1000000, m_CPUThrottle.GetTemperature (), pidos_core_speed (), pidos_core_load ());
	if (pidos_core_like ()[0]) { CString Like; Like.Format ("%d MHz = ca. %s  Pi %d %%  %u C", pidos_core_mhz (), pidos_core_like (), pidos_core_load (), m_CPUThrottle.GetTemperature ()); Text = Like; }
	strncpy (pText, Text, nSize - 1);
	pText[nSize - 1] = 0;
}

int CKernel::Rates (void)
{
	static char Text[1024];
	int nResult = 0;
#if RASPPI >= 5
	return 0;				// no hdmi.txt on the Pi 5: see CheckRate
#endif
	for (int i = RATE_50; i < RATE_COUNT; i++) if (int n = m_Display.RateLines (i, Text, sizeof Text)) nResult |= (n == 1 ? 1 : 0x100) << i;
	return nResult;
}

bool CKernel::SetRate (void)
{
	static char Text[1024];
	if (options.rate == RATE_AUTO) strcpy (Text, "# PiDOS, picture rate: Auto\n");	// as in the image
	else if (!m_Display.RateLines (options.rate, Text, sizeof Text)) return false;
	return StorageHDMI (Text);
}

// after the start: is the rate the right one for this monitor?
void CKernel::CheckRate (void)
{
#if RASPPI >= 5
	return;					// the firmware there always starts with the monitor's own rate
#endif
	if (options.ratetest == 2)			// switched off without an answer: there was no picture
	{
		options.rate = RATE_AUTO;
		options.ratetest = 0;
		options_save ();
	}
	else if (options.ratetest == 1)
	{
		options.ratetest = 2;
		options_save ();
		return;
	}
	else if (options.rate != RATE_AUTO && m_Display.MonitorId () && options.monitor != (int) m_Display.MonitorId ())
	{
		options.rate = RATE_AUTO;		// another monitor
		options.rateset = options.followok = 0;
		options_save ();
	}
	if (options.rate == RATE_AUTO && !options.rateset)	// the first start: 70 Hz as VGA has them
	{
		options.rateset = 1;
		if (Rates () >> RATE_70 & 1)
		{
			options.rate = RATE_70;
			options.ratetest = 1;
			options.monitor = m_Display.MonitorId ();
			options_save ();
			if (SetRate ()) RestartPi ();
			options.ratetest = 2;
		}
		options_save ();
	}
	if (options.rate == RATE_AUTO && SetRate ()) RestartPi ();
}

// The monitor takes the rate of the PC as soon as that has settled. While a new
// rate waits, the monitor stays black: a game that ends shows DOS only once the
// monitor runs at the rate of DOS.
void CKernel::FollowRate (void)
{
	static unsigned s_nSeen, s_nSet, s_nNow, s_nLast, s_nSince, s_nHeld;
	static bool s_bNever, s_bFirst = true;
	unsigned t = m_Timer.GetClockTicks ();
	if (s_bNever || t - s_nLast < 20000) return;		// every 20 ms
	s_nLast = t;
	m_Display.Measure ();					// also for drawing (CDisplayPC::WaitShown)
	if (menu_is_open ()) { s_nHeld = 0; m_Display.Hold (false); return; }
	unsigned nRate = options.follow && options.ratetest == 0 ? pidos_core_refresh () : 0;
	if (nRate && !m_Display.CanShow (nRate)) nRate = 0;
	if (nRate != s_nSeen) { s_nSeen = nRate; s_nSince = t; }
	if (nRate == s_nSet) { if (s_nHeld) { s_nHeld = 0; m_Display.Hold (false); } return; }
	// what the monitor would run at; it is never faster than at the start
	unsigned nBase = m_Display.BaseRate (), nWant = !nRate || nRate >= nBase ? nBase : nRate;
	bool bChange = !s_bFirst && s_nNow > 1 && (nWant + nWant / 100 < s_nNow || nWant > s_nNow + s_nNow / 100);
	if (bChange && !s_nHeld) { s_nHeld = t | 1; m_Display.Hold (true); }
	if (s_nHeld && t - s_nHeld > 3000000) { s_nHeld = 0; m_Display.Hold (false); }	// never settles: show it
	if (t - s_nSince < (s_bFirst ? 1500000u : 300000u)) return;
	s_bFirst = false;
	unsigned nNew = m_Display.Follow (nRate);
	if (s_nHeld) { s_nHeld = 0; m_Display.Hold (false); }
	if (!nNew) { s_bNever = true; return; }
	s_nSet = nRate;
	s_nNow = nNew;
	// no question: a monitor that does not take it is what "follow the PC" in the menu is there for
}

void CKernel::DrawMenu (void)
{
	static u32 Pixels[MENU_W * MENU_H_];
	menu_draw (Pixels);
	m_Display.Show (Pixels, MENU_W, MENU_H_);
}

// ---------------- for net/update.c ----------------

extern "C" int bm_upd_drives_quiet (int bFirst) { if (!bFirst) FilesSync (); return !bFirst; }	// the PC stands, the menu has called core_sync ()
extern "C" void bm_upd_restart (void) { core_save (); options_save (); CKernel::Get ()->RestartPi (); }
extern "C" void bm_upd_say_restart (void) { pidos_message (0, "PiDOS", options.language ? "The update is finished. Please restart the Pi." : "Das Update ist fertig. Bitte den Pi neu starten."); }
extern "C" void bm_upd_show (void) { if (menu_is_open () && menu_dirty ()) CKernel::Get ()->ShowUpdate (); }

// sectors of the card, the same way as those of FatFs (its cache stays right)
extern "C" int bm_sd_read (u32 nSector, u32 nCount, void *p) { return disk_read (0, (BYTE *) p, nSector, nCount) == RES_OK ? 0 : -1; }
extern "C" int bm_sd_write (u32 nSector, u32 nCount, const void *p) { return disk_write (0, (const BYTE *) p, nSector, nCount) == RES_OK ? 0 : -1; }

void CKernel::RestartPi (void)
{
	bm_wlan_sign_off ();		// or the access point refuses us for some minutes
	FilesSync ();
	m_LogBuffer.Flush ();
	StorageClose ();
	reboot ();
}

// Like Linux: a watchdog reset into the firmware's halt partition (63).
void CKernel::PowerOff (void)
{
	bm_wlan_sign_off ();		// or the access point refuses us for some minutes
	FilesSync ();
	m_LogBuffer.Flush ();
	StorageClose ();
	m_ActLED.Off ();
#if RASPPI >= 5
	poweroff ();
#else
	PeripheralEntry ();
	write32 (ARM_PM_RSTS, (read32 (ARM_PM_RSTS) & ARM_PM_RSTS_PART_CLEAR) | ARM_PM_PASSWD | 0x555);
	write32 (ARM_PM_WDOG, ARM_PM_PASSWD | 10);
	write32 (ARM_PM_RSTC, (read32 (ARM_PM_RSTC) & ARM_PM_RSTC_CLEAR) | ARM_PM_PASSWD | ARM_PM_RSTC_REBOOT);
#endif
	for (;;) asm volatile ("wfi");
}

extern "C" void menu_info (char *pText, unsigned nSize) { CKernel::Get ()->Info (pText, nSize); }
extern "C" int menu_rates (void) { return CKernel::Get ()->Rates (); }
extern "C" int menu_log (void) { return CKernel::Get ()->HasLog (); }
extern "C" const char *menu_sound (void) { return CKernel::Get ()->Audio ().State (options.language); }
extern "C" void menu_action (int nAction)
{
	if (nAction == ACT_TONE) { CKernel::Get ()->Audio ().TestTone (); return; }
	if (nAction == ACT_LOG) { CKernel::Get ()->SetLog (!menu_log ()); return; }
	if (nAction == ACT_RATE) { options.monitor = CKernel::Get ()->Display ().MonitorId (); options_save (); CKernel::Get ()->SetRate (); }
	if (nAction == ACT_RESTART_PI || nAction == ACT_RATE) CKernel::Get ()->RestartPi ();
	else CKernel::Get ()->PowerOff ();
}


void CKernel::StartPC (void *)
{
	// the C++ parts of the core have been set up by Circle already
	if (!pidos_core_init ())
	{
		pidos_message (1, "PiDOS", options.language ? "The PC does not start. Are files missing in the folder roms?" : "Der PC startet nicht. Fehlen Dateien im Ordner roms?");
		return;
	}
	s_bRunning = true;
#if RASPPI >= 5
	GuardOwnTable ();
#endif
	pidos_core_run ();
	s_bRunning = false;
}

void CKernel::IPIHandler (unsigned nCore, unsigned nIPI)
{
	if (nIPI == IPI_PROFILE) ProfileSample (nCore);
	else CMultiCoreSupport::IPIHandler (nCore, nIPI);
}

void CKernel::MainLoop (void)
{
	TStorageProgress *pProgress = [] (const char *pText) { s_pThis->m_Display.Status (pText); };
#if RASPPI >= 5
	Pi5CardPower ();
#endif
	if (!m_EMMC.Initialize () || !StorageInit (&m_EMMC, m_EMMC.GetSize (), pProgress))
	{
		Message ("Error / Fehler", "The SD card cannot be used.\nWrite the image again or try another card.\n\n"
			 "Die SD-Karte läßt sich nicht benutzen.\nBitte das Image neu schreiben oder\neine andere Karte versuchen.");
		return;
	}
	m_LogBuffer.EnableFile ();
	if (StorageConfig ())
	{
#if RASPPI >= 5
		// the firmware has started us without these lines: once more, with them
		m_Logger.Write (From, LogNotice, "starting again with the new config.txt");
		RestartPi ();
#endif
	}
	m_Logger.Write (From, LogNotice, "starting the PC");
	m_LogBuffer.Flush ();
	ThreadsStart ();
	options_load ();			// sys/pidos.ini
	CheckRate ();
	if (strcmp (m_Options.GetSoundDevice (), "none") != 0)
		m_Audio.Init (&m_Interrupt);
	ThreadsStartPC (StartPC);
#if RASPPI >= 5
	pidos_pi_speed = 200;
	{	// what a core reads before its MMU is on must be in the memory itself. Cleaning by set
		// and way, as Circle does, says nothing about the cache the Pi 5's four cores share.
		extern unsigned char _end;
		CleanDataCacheRange (MEM_KERNEL_START, (uintptr) &_end - MEM_KERNEL_START);
	}
	GuardStart ();
	m_CPUThrottle.RegisterSystemThrottledHandler (SystemStateUnderVoltageOccurred | SystemStateThrottlingOccurred,
		[] (TSystemThrottledState State, void *)
		{
			s_pThis->m_Logger.Write ("power", LogWarning, "%s%s", State & SystemStateUnderVoltageOccurred ? "the power supply is too weak (under-voltage) " : "",
						 State & SystemStateThrottlingOccurred ? "the Pi had to slow down" : "");
		});
#endif
	if (!CMultiCoreSupport::Initialize ())
	{
		Message ("Error / Fehler", "The processor cores do not start.\nDie Prozessorkerne starten nicht.");
		return;
	}

	// the devices take 2 to 4 seconds to come up, the PC does not wait for them
	m_bUSB = strcmp (m_Options.GetAppOptionString ("usb", "on"), "off") != 0;	// off: for QEMU
	if (m_bUSB)
	{
		m_Logger.Write (From, LogNotice, "starting USB");
		CTimer::s_pWaitHandler = WhileUSBStarts;
		if (!m_USBHCI.Initialize ()) m_Logger.Write (From, LogError, "USB does not start");
		CTimer::s_pWaitHandler = nullptr;
		m_Logger.Write (From, LogNotice, "USB is ready");
	}

	bool bMeasure = false;				// without sys/log.txt nothing is measured
	unsigned nLast = m_Timer.GetTicks (), nSeconds = 0;
	bool bBluetooth = strcmp (m_Options.GetAppOptionString ("bluetooth", "on"), "off") != 0;
	bool bWLAN = strcmp (m_Options.GetAppOptionString ("wlan", "on"), "off") != 0;
	bool bFollow = strcmp (m_Options.GetAppOptionString ("follow", "on"), "off") != 0;	// off: for QEMU
	bool bMenu = false, bSecond = false, bAsked = false;
	for (;;)
	{
		UpdateInput ();
		if (bBluetooth) bt_service (options.bluetooth);
		if (s_bRunning) pad_poll ();
		if (bWLAN) bm_net_service ();
		bm_upd_service ();
		pcnet_lan = options.netlan;
		MIDIUpdate ();
		m_Audio.SetVolume (options.volume);
		m_Display.SetFilter (options.filter, options.overlay);
		m_Display.SetShape (options.shape, options.border);
		m_Audio.Update (options.sound);
		if (menu_is_open ())
		{
			if (menu_dirty () || !bMenu || bSecond) DrawMenu ();
			bMenu = true;
			bSecond = false;
		}
		else if (bMenu) { bMenu = false; m_Display.Redraw (); }
		else if (!s_bMessage && !s_bFatal) m_Display.Update ();
		if (s_bRunning && bFollow && nSeconds >= 3) FollowRate ();
		if (s_bOff) { m_Timer.MsDelay (500); PowerOff (); }
		if (s_bMessage)
		{
			Message (s_Title, s_Text);
			s_bMessage = false;
			if (!s_bFatal) m_Timer.MsDelay (3000);
		}
		if (m_Timer.GetTicks () - nLast >= HZ)
		{
			nLast += HZ;
			if (m_Display.IsSplash () && !s_bFatal && nSeconds == 25) ShowLog (options.language ? "PiDOS " PIDOS_VERSION " - the PC shows no picture" : "PiDOS " PIDOS_VERSION " - der PC zeigt kein Bild");
			bSecond = true;
			// no question: a picture for 20 seconds says the new rate is right;
			// switched off before that, the next start goes back to Auto (CheckRate)
			if (options.ratetest == 2 && !bAsked && s_bRunning && nSeconds >= 20) { bAsked = true; options.ratetest = 0; options_save (); }
			m_CPUThrottle.Update ();
#if RASPPI >= 5
			Pi5Fan (m_CPUThrottle.GetTemperature ());
			GuardCheck ();
			char Guard[420];
			if (GuardReport (Guard, sizeof Guard)) m_Logger.Write ("guard", LogWarning, "%s", Guard);
			static bool bSlow = false;
			if (!bSlow && GuardCount () >= 10)			// nothing else helps: does it run with less?
			{
				bSlow = true;
				m_CPUThrottle.SetSpeed (CPUSpeedLow, FALSE);
				m_Logger.Write ("guard", LogWarning, "too many errors: the clock of the Pi goes down to %u MHz", m_CPUThrottle.GetMinClockRate () / 1000000);
			}
#endif
			if (!bMenu)
			{
				CString Speed;
				if (options.speed && s_bRunning)
				{
					Speed.Format ("PC %3d%%\nPi %3d%%", pidos_core_speed (), pidos_core_load ());
					if (options.turbo) { CString MHz; MHz.Format ("\n%3d MHz\n%s\n%s", pidos_core_mhz (), options.language ? "like" : "etwa", pidos_core_like ()); Speed.Append (MHz); }
				}
				if (ShotMessage ()[0]) Speed = ShotMessage ();
				m_Display.SetCorner (Speed);
			}
			if (++nSeconds % 2 == 0) { FilesSync (); net_files_idle (); }
			if (nSeconds == 5 || nSeconds == 20 || nSeconds % 60 == 0)
				m_Logger.Write (From, LogNotice, "PC %d %%, %u pictures, drawing max %u us, %u MHz, %u C",
						s_bRunning ? pidos_core_speed () : -1, m_Display.m_nShown, m_Display.m_nMaxUs,
						m_CPUThrottle.GetClockRate () / 1000000, m_CPUThrottle.GetTemperature ());
			if (nSeconds % 10 == 0 && m_LogBuffer.HasFile () && s_bRunning && !menu_is_open ())
			{
				char Text[900];
				pidos_core_perf (Text, sizeof Text);
				m_Logger.Write ("speed", LogNotice, "%s", Text);
				ProfileLog (&m_Logger);
			}
			m_LogBuffer.Flush ();
			if (bMeasure && !m_LogBuffer.HasFile ()) { bMeasure = false; pidos_measure = 0; ProfileStop (); }
		}
		if (!bMeasure && m_LogBuffer.HasFile ()) { bMeasure = true; pidos_measure = 1; ProfileStart (); }	// the menu can switch it on
	}
}
