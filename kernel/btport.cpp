//
// btport.cpp -- the kernel side of bluetooth.c, and the USB pads
//
#include "kernel.h"
#include "btport.h"
#include "storage.h"
#include "../core/pad.h"
#include <circle/bcm2835int.h>
#include <circle/bcmpropertytags.h>
#include <circle/machineinfo.h>
#include <circle/string.h>
#include <circle/synchronize.h>
#include <circle/timer.h>
#include <circle/util.h>
#include <circle/usb/usbgamepad.h>
#include <stdarg.h>

uint64_t bt_micros (void) { return CTimer::GetClockTicks64 (); }
void bt_critical (int bEnter) { if (bEnter) EnterCritical (IRQ_LEVEL); else LeaveCritical (); }
uint32_t bt_uart_clock (void) { return CMachineInfo::Get ()->GetClockRate (CLOCK_ID_UART); }

void bt_take_uart (void)
{
	CKernel::Get ()->LogBuffer ().SerialOff ();
	CKernel::Get ()->Interrupt ().ConnectIRQ (ARM_IRQ_UART, [] (void *) { bt_interrupt (); }, nullptr);
}

int bt_gpio (uint32_t nGPIO, uint32_t nState)
{
	struct { TPropertyTag Tag; u32 nGPIO, nDirection, nPolarity, nTermEnable, nTermPullUp, nState; } PACKED Config;
	memset (&Config, 0, sizeof Config);
	Config.nGPIO = nGPIO;
	Config.nDirection = 1;
	Config.nState = nState;
	CBcmPropertyTags Tags;
	return Tags.GetTag (0x00038043, &Config, sizeof Config, 24) ? 0 : -1;	// SET_GPIO_CONFIG
}

int bt_load (const char *pName, void *pTo, int nMax) { CString Path; Path.Format ("SD:/sys/%s", pName); return StorageLoad (Path, pTo, nMax); }
int bt_save (const char *pName, const void *pFrom, int nSize) { CString Path; Path.Format ("SD:/sys/%s", pName); return StorageSave (Path, pFrom, nSize) ? 0 : -1; }

void kprintf (const char *pFormat, ...)
{
	CString Text;
	va_list Args;
	va_start (Args, pFormat);
	Text.FormatV (pFormat, Args);
	va_end (Args);
	size_t n = Text.GetLength ();
	if (n && ((const char *) Text)[n - 1] == '\n') ((char *) (const char *) Text)[n - 1] = 0;
	static const struct { const char *pTag, *pName; } Tags[] = { { "[BT] ", "bluetooth" }, { "[WLAN] ", "wlan" }, { "[NET] ", "net" }, { "[SMB] ", "smb" } };
	for (auto &t : Tags)
		if (strncmp (Text, t.pTag, strlen (t.pTag)) == 0) { CLogger::Get ()->Write (t.pName, LogNotice, "%s", (const char *) Text + strlen (t.pTag)); return; }
	CLogger::Get ()->Write ("net", LogNotice, "%s", (const char *) Text);
}

// ---------------- USB pads ----------------

static CUSBGamePadDevice * volatile s_pPad[4];
static TGamePadState s_State[4];
static volatile bool s_bNew[4];

static int Scale (const TGamePadState &S, int i)
{
	if (i >= S.naxes || S.axes[i].maximum <= S.axes[i].minimum) return 0;
	return (int) ((s64) (S.axes[i].value - S.axes[i].minimum) * 65535 / (S.axes[i].maximum - S.axes[i].minimum)) - 32768;
}

void PadsUpdate (CDeviceNameService &rNames)
{
	for (unsigned i = 0; i < 4; i++)
	{
		if (!s_pPad[i])
		{
			CUSBGamePadDevice *p = (CUSBGamePadDevice *) rNames.GetDevice ("upad", i + 1, FALSE);
			if (!p) continue;
			s_State[i] = *p->GetInitialState ();
			s_pPad[i] = p;
			s_bNew[i] = true;
			p->RegisterRemovedHandler ([] (CDevice *, void *pIndex) { s_pPad[(uintptr) pIndex] = nullptr; s_bNew[(uintptr) pIndex] = true; }, (void *) (uintptr) i);
			p->RegisterStatusHandler ([] (unsigned n, const TGamePadState *pState) { if (n < 4) { s_State[n] = *pState; s_bNew[n] = true; } });
			CLogger::Get ()->Write ("pad", LogNotice, "pad %u found, %d buttons, %d axes, %d hats, properties %x", i + 1, s_State[i].nbuttons, s_State[i].naxes, s_State[i].nhats, p->GetProperties ());
		}
		if (!s_bNew[i]) continue;
		EnterCritical (IRQ_LEVEL);
		TGamePadState S = s_State[i];
		CUSBGamePadDevice *p = s_pPad[i];
		s_bNew[i] = false;
		LeaveCritical ();
		u32 nBits = 0;
		if (p && p->GetProperties () & GamePadPropertyIsKnown)
		{
			static const struct { u32 nFrom, nTo; } Map[] = {
				{ GamePadButtonA, 1 << 0 }, { GamePadButtonB, 1 << 1 }, { GamePadButtonX, 1 << 2 }, { GamePadButtonY, 1 << 3 },
				{ GamePadButtonLB, 1 << 4 }, { GamePadButtonRB, 1 << 5 }, { GamePadButtonLT, 1 << 6 }, { GamePadButtonRT, 1 << 7 },
				{ GamePadButtonSelect | GamePadButtonMinus, 1 << 8 }, { GamePadButtonStart | GamePadButtonPlus, 1 << 9 },
				{ GamePadButtonL3, 1 << 10 }, { GamePadButtonR3, 1 << 11 }, { GamePadButtonGuide, 1 << 12 },
				{ GamePadButtonLeft, PAD_LEFT }, { GamePadButtonRight, PAD_RIGHT }, { GamePadButtonUp, PAD_UP }, { GamePadButtonDown, PAD_DOWN } };
			for (auto &m : Map) if (S.buttons & m.nFrom) nBits |= m.nTo;
		}
		else
		{
			nBits = S.buttons & 0xFFF;		// a simple pad: in its own order
			static const u32 Hat[8] = { PAD_UP, PAD_UP | PAD_RIGHT, PAD_RIGHT, PAD_DOWN | PAD_RIGHT, PAD_DOWN, PAD_DOWN | PAD_LEFT, PAD_LEFT, PAD_UP | PAD_LEFT };
			if (S.nhats && S.hats[0] >= 0 && S.hats[0] < 8) nBits |= Hat[S.hats[0]];
		}
		pad_set (i, p != nullptr, nBits, Scale (S, 0), Scale (S, 1));
	}
}
