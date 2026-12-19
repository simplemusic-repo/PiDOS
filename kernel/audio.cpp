//
// audio.cpp -- every sound source of 86Box fills a queue of its own; here they
// are brought to the rate of the sound device and added up.
//
#include "audio.h"
#include "../core/pidos.h"
#include <circle/devicenameservice.h>
#include <circle/logger.h>
#include <circle/string.h>
#include <circle/synchronize.h>
#include <circle/util.h>
#include <circle/sound/hdmisoundbasedevice.h>
#include <circle/sound/pwmsoundbasedevice.h>
#if RASPPI >= 4			// Circle has USB sound for the Pi 4/400 only
#include <circle/sound/usbsoundbasedevice.h>
#include <circle/usb/usbaudiostreaming.h>
#endif

static const char From[] = "audio";

#define SOURCES		12
#define QUEUE		16384		// stereo frames, power of 2
#define BLOCK		256

struct TSource
{
	volatile bool bUsed;
	unsigned nRate;
	volatile unsigned nIn, nOut;	// only the writer moves nIn, only the reader nOut
	u32 nPhase;			// 16 bits of fraction
	bool bRunning;
	s16 Data[QUEUE][2];
};
static TSource s_Source[SOURCES];

extern "C" void *pidos_audio_open (int nRate)
{
	for (TSource &S : s_Source)
	{
		if (S.bUsed) continue;
		S.nRate = nRate;
		S.nIn = S.nOut = 0;
		S.nPhase = 0;
		S.bRunning = false;
		DataMemBarrier ();
		S.bUsed = true;
		return &S;
	}
	return nullptr;
}

extern "C" void pidos_audio_close (void *p) { if (p) ((TSource *) p)->bUsed = false; }

extern "C" void pidos_audio (void *p, const void *pBuffer, int nFrames, int)
{
	TSource *S = (TSource *) p;
	const s16 *s = (const s16 *) pBuffer;
	if (!S || S->nIn - S->nOut + nFrames > QUEUE) return;	// nobody listens
	unsigned n = S->nIn;
	for (int i = 0; i < nFrames; i++, n++)
	{
		S->Data[n % QUEUE][0] = s[2 * i];
		S->Data[n % QUEUE][1] = s[2 * i + 1];
	}
	DataMemBarrier ();
	S->nIn = n;
}

CAudio::CAudio (void)
:	m_pSound (nullptr), m_nRate (48000), m_nVolume (8), m_bUSB (false), m_bUSBFailed (false)
{
}

void CAudio::Start (CInterruptSystem *pInterrupt, unsigned nWhere)
{
	if (nWhere == USB) { m_bUSB = true; return; }
	if (nWhere == Off) return;
	if (nWhere == Jack) m_pSound = new CPWMSoundBaseDevice (pInterrupt, m_nRate, 1024);
	else m_pSound = new CHDMISoundBaseDevice (pInterrupt, m_nRate, 384 * 4);
	m_pSound->SetWriteFormat (SoundFormatSigned16, 2);
	if (!m_pSound->AllocateQueueFrames (m_nRate / 10) || !m_pSound->Start ())
	{
		CLogger::Get ()->Write (From, LogWarning, "sound does not start");
		m_pSound = nullptr;	// not deleted: an interrupt may still be on its way
		return;
	}
	CLogger::Get ()->Write (From, LogNotice, "sound: %s", nWhere == Jack ? "jack" : "HDMI");
}

#if RASPPI >= 4

void CAudio::UpdateUSB (void)
{
	if (m_pSound)
	{
		if (m_pSound->IsActive ()) return;
		CLogger::Get ()->Write (From, LogNotice, "USB sound card gone");
		delete m_pSound;
		m_pSound = nullptr;
	}
	CUSBAudioStreamingDevice *pCard = nullptr;
	for (unsigned i = 1; i <= 8 && !pCard; i++)
	{
		CString Name;
		Name.Format ("uaudio1-%u", i);
		CUSBAudioStreamingDevice *p =
			(CUSBAudioStreamingDevice *) CDeviceNameService::Get ()->GetDevice (Name, FALSE);
		if (!p) break;
		if (p->GetDeviceInfo ().IsOutput) pCard = p;
	}
	if (!pCard) { m_bUSBFailed = false; return; }
	if (m_bUSBFailed) return;

	CUSBAudioStreamingDevice::TDeviceInfo Info = pCard->GetDeviceInfo ();
	bool b48 = false, b44 = false;
	for (unsigned i = 0; i < Info.SampleRateRanges; i++)
	{
		unsigned nMin = Info.SampleRateRange[i].Min, nMax = Info.SampleRateRange[i].Max;
		if (nMin <= 48000 && 48000 <= nMax) b48 = true;
		if (nMin <= 44100 && 44100 <= nMax) b44 = true;
	}
	m_nRate = b48 || !b44 ? 48000 : 44100;
	CSoundBaseDevice *pSound = new CUSBSoundBaseDevice (m_nRate);
	pSound->SetWriteFormat (SoundFormatSigned16, 2);
	if (!pSound->AllocateQueueFrames (m_nRate / 10) || !pSound->Start ())
	{
		CLogger::Get ()->Write (From, LogWarning, "USB sound card does not start");
		delete pSound;
		m_bUSBFailed = true;
		return;
	}
	// cards often start muted or very quiet
	CSoundController *pControl = pSound->GetController ();
	if (pControl)
	{
		const CSoundController::TJack Out = CSoundController::JackDefaultOut;
		const CSoundController::TChannel All = CSoundController::ChannelAll;
		if (pControl->GetControlInfo (CSoundController::ControlMute, Out, All).Supported)
			pControl->SetControl (CSoundController::ControlMute, Out, All, 0);
		CSoundController::TControlInfo V = pControl->GetControlInfo (CSoundController::ControlVolume, Out, All);
		if (V.Supported)
			pControl->SetControl (CSoundController::ControlVolume, Out, All,
					      V.RangeMax < 0 ? V.RangeMax : V.RangeMin > 0 ? V.RangeMin : 0);
	}
	m_pSound = pSound;
	CLogger::Get ()->Write (From, LogNotice, "USB sound card plays, %u Hz", m_nRate);
}

#else

void CAudio::UpdateUSB (void) {}

#endif

void CAudio::Update (void)
{
	if (m_bUSB) UpdateUSB ();
	if (!m_pSound) return;
	while (m_pSound->GetQueueFramesAvail () < m_nRate * 30 / 1000)
	{
		static s32 Mix[BLOCK][2];
		static s16 Out[BLOCK][2];
		memset (Mix, 0, sizeof Mix);
		for (TSource &S : s_Source)
		{
			if (!S.bUsed) continue;
			unsigned nHave = S.nIn - S.nOut, nWant = S.nRate * 50 / 1000;
			if (!S.bRunning)
			{
				if (nHave < nWant) continue;
				S.bRunning = true;
			}
			// the two clocks are never quite equal: up to 0.5 % faster or slower
			u32 nStep = (u32) (((u64) S.nRate << 16) / m_nRate);
			int nTrim = ((int) nHave - (int) nWant) * 4;
			if (nHave > 4 * nWant) { S.nOut = S.nIn - nWant; nTrim = 0; }
			if (nTrim > 328) nTrim = 328;
			if (nTrim < -328) nTrim = -328;
			nStep += nTrim;
			unsigned n = S.nOut, nIn = S.nIn;
			DataMemBarrier ();
			for (unsigned i = 0; i < BLOCK; i++)
			{
				if (nIn - n < 2) { S.bRunning = false; break; }
				const s16 *a = S.Data[n % QUEUE], *b = S.Data[(n + 1) % QUEUE];
				int f = S.nPhase >> 2;
				Mix[i][0] += a[0] + ((b[0] - a[0]) * f >> 14);
				Mix[i][1] += a[1] + ((b[1] - a[1]) * f >> 14);
				S.nPhase += nStep;
				n += S.nPhase >> 16;
				S.nPhase &= 0xFFFF;
				if ((int) (nIn - n) < 0) n = nIn;
			}
			DataMemBarrier ();
			S.nOut = n;
		}
		for (unsigned i = 0; i < BLOCK; i++)
			for (unsigned c = 0; c < 2; c++)
			{
				s32 v = Mix[i][c] * (int) (m_nVolume * m_nVolume) / 64;
				Out[i][c] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
			}
		if (m_pSound->Write (Out, sizeof Out) != (int) sizeof Out) break;
	}
}
