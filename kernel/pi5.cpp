//
// pi5.cpp -- the board of a Raspberry Pi 5 and 500: power switches and pins of the
// radio and the SD card, and the fan.
//
// Taken over from Pi4000, where the Pi 500 part was written and tried on a real one by
// hrwath. The places on the first Pi 5 (chip stepping C) are those of Linux
// (pinctrl-bcm2712.c) and Circle; they have not been tried by us.
//
#if RASPPI >= 5
#include "pi5.h"
#include "pi5tree.h"
#include <circle/bcm2712.h>
#include <circle/devicetreeblob.h>
#include <circle/gpiopin.h>
#include <circle/logger.h>
#include <circle/machineinfo.h>
#include <circle/memio.h>
#include <circle/timer.h>

static bool SteppingD (void) { return CMachineInfo::Get ()->GetSoCStepping () >= SoCSteppingD0; }

static void Field (uintptr nReg, unsigned nShift, u32 nMask, u32 nValue)
{
	write32 (nReg, (read32 (nReg) & ~(nMask << nShift)) | nValue << nShift);
}

// what a pin of the chip does (not of the 40-pin header), 0: a plain pin
static void Function (unsigned nPin, unsigned nFunction)
{
	unsigned n = SteppingD () ? nPin - 24 + 16 : nPin;	// D left out the pins nobody uses
	Field (ARM_PINCTRL1_BASE + n / 8 * 4, n % 8 * 4, 15, nFunction);
}

enum { NoPull = 0, PullUp = 2 };
static void Pull (unsigned nPin, unsigned nPull)
{
	unsigned n = SteppingD () ? nPin - 18 + 75 : nPin + 112;
	Field (ARM_PINCTRL1_BASE + n / 15 * 4, n % 15 * 2, 3, nPull);
}

static void Output (unsigned nPin, bool bOn)
{
	Field (ARM_GPIO1_DATA0, nPin, 1, bOn);		// the level first
	Field (ARM_GPIO1_IODIR0, nPin, 1, 0);
	Function (nPin, 0);
}

extern "C" void pi5_wlan_power (int bOn) { Output (28, bOn); }

extern "C" void pi5_wlan_pins (void)
{
	static const u8 C[6] = { 4, 4, 4, 3, 4, 3 };	// "sd2" has another number on every pin
	for (unsigned i = 0; i < 6; i++)		// clock, command, four data lines
	{
		Pull (30 + i, i ? PullUp : NoPull);
		Function (30 + i, SteppingD () ? 1 : C[i]);
	}
	Field (PI5_SDIO + 0x444, 0, 3, 2);		// SD, not eMMC
	Field (PI5_SDIO + 0x400, 30, 3, 2);		// the card is always there
}

extern "C" void pi5_bt_power (int bOn) { Output (29, bOn); }

extern "C" void pi5_bt_pins (void)
{
	for (unsigned i = 0; i < 4; i++)		// RTS, CTS, TXD, RXD
	{
		Pull (24 + i, i & 1 ? PullUp : NoPull);
		Function (24 + i, i == 0 && !SteppingD () ? 3 : 4);
	}
}

static const u8 *Address (const char *pPath, const char *pName)
{
	u32 n = 0;
	const CDeviceTreeBlob *pTree = CMachineInfo::Get ()->GetDTB ();
	const u8 *p = pTree ? dt_prop (pTree->GetBlob (), pPath, pName, &n, 0) : nullptr;
	if (!p || n != 6) return nullptr;
	for (unsigned i = 0; i < 6; i++) if (p[i]) return p;
	return nullptr;
}

extern "C" const u8 *pi5_wlan_mac (void)
{
	const u8 *p = Address ("/axi/mmc@1100000/wifi", "local-mac-address");
	return p && !(p[0] & 1) ? p : nullptr;
}

extern "C" const u8 *pi5_bt_addr (void) { return Address ("/soc/serial@7d50c000/bluetooth", "local-bd-address"); }

// The bootloader may leave the card in a fast mode with 1.8 V signals; only without
// power it forgets that.
void Pi5CardPower (void)
{
	const unsigned PinLowVoltage = 3, PinPower = 4;
	write32 (0x1000FFF02CUL, read32 (0x1000FFF02CUL) & ~4u);	// no clock to the card
	Field (ARM_GPIO2_DATA0, PinPower, 1, 0);
	Field (ARM_GPIO2_IODIR0, PinPower, 1, 0);
	CTimer::SimpleMsDelay (100);
	Field (ARM_GPIO2_DATA0, PinLowVoltage, 1, 0);
	Field (ARM_GPIO2_IODIR0, PinLowVoltage, 1, 0);
	Field (ARM_GPIO2_DATA0, PinPower, 1, 1);
	CTimer::SimpleMsDelay (50);
	Field (0x1000FFF400UL, 30, 3, 2);		// the switch in the slot is on a pin: there is a card
}

// The socket on the board: full speed or off, the RP1's pin 45, low is on. The Pi 500 has none.
void Pi5Fan (unsigned nTemperature)
{
	static CGPIOPin *s_pPin;
	static int s_nOn = -1;
	if (CMachineInfo::Get ()->GetMachineModel () != MachineModel5) return;
	int nWant = nTemperature == 0 || nTemperature >= 60 ? 1 : nTemperature < 50 ? 0 : s_nOn == 1;
	if (nWant == s_nOn) return;
	if (!s_pPin)
	{
		s_pPin = new CGPIOPin;
		s_pPin->AssignPin (45);
		s_pPin->SetMode (GPIOModeOutput, FALSE);
	}
	s_pPin->Write (nWant ? LOW : HIGH);
	s_nOn = nWant;
	CLogger::Get ()->Write ("fan", LogNotice, "%s at %u C", nWant ? "on" : "off", nTemperature);
}

#endif
