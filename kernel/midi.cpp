//
// midi.cpp -- MIDI from the PC to a USB-MIDI cable. The PC's thread puts packets
// of the USB MIDI class into a queue, core 0 sends them.
//
#include "midi.h"
#include "../core/pidos.h"
#include <circle/devicenameservice.h>
#include <circle/logger.h>
#include <circle/synchronize.h>
#include <circle/usb/usbmidi.h>

#define QUEUE	16384			// packets, power of 2: a bank of sounds for an MT-32 fits
#define BLOCK	16			// so many at once: a cable takes 1 ms for each

static u8 s_Queue[QUEUE][4];
static volatile unsigned s_nIn, s_nOut;
static CUSBMIDIDevice *volatile s_pCable;

static void Put (unsigned nCode, u8 a, u8 b, u8 c)
{
	unsigned n = s_nIn;
	if (n - s_nOut >= QUEUE) return;
	u8 *p = s_Queue[n % QUEUE];
	p[0] = nCode; p[1] = a; p[2] = b; p[3] = c;
	DataMemBarrier ();
	s_nIn = n + 1;
}

extern "C" void pidos_midi (const u8 *pMsg, int n)
{
	if (!s_pCable || n < 1) return;		// nothing old when it is plugged in
	u8 s = pMsg[0];
	if (s != 0xF0)
	{
		if (s < 0x80 || n > 3) return;
		unsigned nCode = s < 0xF0 ? s >> 4 : n == 1 ? (s >= 0xF8 ? 15 : 5) : n;
		Put (nCode, s, n > 1 ? pMsg[1] : 0, n > 2 ? pMsg[2] : 0);
		return;
	}
	if (s_nIn - s_nOut + n / 3 + 1 >= QUEUE) return;	// whole or not at all
	while (n > 3) { Put (4, pMsg[0], pMsg[1], pMsg[2]); pMsg += 3; n -= 3; }
	Put (4 + n, pMsg[0], n > 1 ? pMsg[1] : 0, n > 2 ? pMsg[2] : 0);
}

extern "C" const char *pidos_midi_cable (void) { return s_pCable ? "USB-MIDI" : nullptr; }

void MIDIUpdate (void)
{
	static unsigned nErrors;
	CUSBMIDIDevice *p = (CUSBMIDIDevice *) CDeviceNameService::Get ()->GetDevice ("umidi1", FALSE);
	if (p != s_pCable)
	{
		CLogger::Get ()->Write ("midi", LogNotice, p ? "USB-MIDI is there" : "USB-MIDI is gone");
		nErrors = 0;
		s_nOut = s_nIn;
		s_pCable = p;
	}
	if (!p || s_nIn == s_nOut) return;
	u8 Data[BLOCK * 4];
	unsigned n = 0, nOut = s_nOut;
	DataMemBarrier ();
	while (n < BLOCK && nOut != s_nIn)
	{
		for (unsigned i = 0; i < 4; i++) Data[n * 4 + i] = s_Queue[nOut % QUEUE][i];
		n++; nOut++;
	}
	if (!p->SendEventPackets (Data, n * 4) && nErrors++ < 3)
		CLogger::Get ()->Write ("midi", LogWarning, "USB-MIDI does not take it");
	DataMemBarrier ();
	s_nOut = nOut;
}
