//
// screen5.h -- the screen of a Raspberry Pi 5 and 500
//
// The firmware there has no frame buffer with several pages: it sets up one picture and
// names it in the device tree. The pages are ours, and the picture unit is told which of
// them to show from the next picture on. Where that does not work (a chip we do not
// know), every page is copied into the firmware's picture.
//
#ifndef _screen5_h
#define _screen5_h

#include <circle/types.h>

class CBcmFrameBuffer;

class CScreen5
{
public:
	bool Find (void);			// what the firmware has set up
	bool Open (unsigned w, unsigned h, unsigned nPages);

	unsigned SignalWidth (void) const { return m_nSignalW; }
	unsigned SignalHeight (void) const { return m_nSignalH; }
	u64 GetBuffer (void) const { return m_nMemory; }
	u32 GetPitch (void) const { return m_nPitch; }
	void SetVirtualOffset (unsigned, unsigned y);	// shows page y / h
	void Written (unsigned nPage, unsigned y0, unsigned y1);	// something was drawn outside of a new page

	// registers of the output that shows it; 0: not known
	u64 LineReg (void) const { return m_bLists ? m_nLineReg : 0; }
	u64 ValveReg (void) const { return 0x107C410000UL + m_nOutput * 0x1000; }
	u64 HDMIReg (void) const { return 0x107C701400UL + m_nOutput * 0x5000; }
	u64 PacketReg (void) const { return 0x107C703800UL + m_nOutput * 0x5000; }

private:
	bool UseLists (void);
	void Copy (unsigned nPage, unsigned y0, unsigned y1);

	unsigned m_nSignalW = 0, m_nSignalH = 0;
	u64 m_nFirmware = 0;			// the firmware's picture, 0: none
	unsigned m_nFirmwarePitch = 0, m_nFirmwareBytes = 0;
	int m_nVersion = 0;			// of the picture unit, 0: not known
	unsigned m_nOutput = 0;
	u64 m_nLineReg = 0;
	bool m_bLists = false;
	u64 m_nMemory = 0;
	u32 m_nPitch = 0;
	unsigned m_nWidth = 0, m_nHeight = 0, m_nPages = 0, m_nShown = 0;
};

#endif
