//
// display.h -- the picture of the PC on the monitor, scaled to 4:3
//
#ifndef _display_h
#define _display_h

#include <circle/bcmframebuffer.h>
#include <circle/types.h>

class CDisplayPC
{
public:
	CDisplayPC (void);
	bool Initialize (void);
	void Update (void);			// core 0: shows a new picture if there is one
	void Text (const char *pTitle, const char *pText);	// full screen message

	unsigned GetWidth (void) const { return m_nWidth; }
	unsigned GetHeight (void) const { return m_nHeight; }
	unsigned m_nShown, m_nMaxUs;

private:
	void Draw (const u32 *pPixels, unsigned nPitch, unsigned w, unsigned h);

	CBcmFrameBuffer *m_pFrameBuffer;
	unsigned m_nWidth, m_nHeight;		// of the screen
	unsigned m_nPicWidth, m_nPicHeight;	// the 4:3 picture in it
	unsigned m_nPage, m_nPages;
};

#endif
