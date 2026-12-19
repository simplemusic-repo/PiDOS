//
// audio.h -- sound of the PC over HDMI, the jack or a USB sound card
//
#ifndef _audio_h
#define _audio_h

#include <circle/interrupt.h>
#include <circle/sound/soundbasedevice.h>

class CAudio
{
public:
	CAudio (void);
	enum { Off, HDMI, Jack, USB };
	void Start (CInterruptSystem *pInterrupt, unsigned nWhere);
	void SetVolume (unsigned n) { m_nVolume = n; }	// 0..10
	void Update (void);			// core 0, often

private:
	void UpdateUSB (void);
	CSoundBaseDevice *m_pSound;
	unsigned m_nRate, m_nVolume;
	bool m_bUSB, m_bUSBFailed;
};

#endif
