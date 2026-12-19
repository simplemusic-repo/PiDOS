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
	// SHAPE_ of menu.h: form of the monitor; border: 0 none, 1 narrow, 2 wide
	void SetShape (unsigned nShape, unsigned nBorder);
	void Splash (void);			// the start picture, until the PC shows something
	void Status (const char *pText);	// small line below it
	void Blink (void);			// its three dots; called by the timer, 100 times a second
	bool IsSplash (void) const { return m_bSplash; }
	void Update (void);			// core 0: shows a new picture if there is one
	void Show (const u32 *pPixels, unsigned w, unsigned h);	// at once, instead of the PC
	void Redraw (void);			// the last picture of the PC again
	void SetCorner (const char *pText);	// up to 3 lines of 8 characters at the top right
	void Text (const char *pTitle, const char *pText);	// full screen message

	unsigned GetWidth (void) const { return m_nWidth; }
	unsigned GetHeight (void) const { return m_nHeight; }
	unsigned m_nShown, m_nMaxUs;

private:
	void Draw (const u32 *pPixels, unsigned nPitch, unsigned w, unsigned h);

	void DrawCorner (u8 *pPage);

	void FillSplash (unsigned x, unsigned y, unsigned w, unsigned h, u32 nColor);

	volatile bool m_bSplash;
	unsigned m_nBlink;
	char m_Status[64];
	CBcmFrameBuffer *m_pFrameBuffer;
	char m_Corner[64];
	unsigned m_nCornerOld;			// pages with an older text in the corner
	unsigned m_nWidth, m_nHeight;		// of the screen
	unsigned m_nPicWidth, m_nPicHeight;	// the 4:3 picture in it
	unsigned m_nPanelWidth, m_nPanelHeight;	// form of the glass, 0: not known
	unsigned m_nShape, m_nBorder;
	unsigned m_nPage, m_nPages;
};

#endif
