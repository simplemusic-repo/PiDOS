// Circle's real keyboard class with made-up keyboards: boot, 8BitDo, Arduino, one that pads its reports.
// After it Pi4000's test of the report reader itself.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define private public
#define protected public
#include <circle/usb/usbkeyboard.h>
#include <circle/usb/usbdevicefactory.h>
#include <circle/usb/usbgamepadstandard.h>
#include <circle/usb/usbmouse.h>
#include <circle/usb/usbtouchscreen.h>
#include <circle/usb/usbhostcontroller.h>
#include <circle/usb/usbdevice.h>
#include <circle/devicenameservice.h>
#include <circle/logger.h>
#include <circle/koptions.h>
#include <circle/classallocator.h>
#include <circle/input/keyboardbehaviour.h>
#undef private
#undef protected
static int bad;
#define CHECK(x) do { if (!(x)) { printf ("line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static u8 zero[65536] __attribute__((aligned(64)));
static const u8 *desc; static int desclen, desc_fails, asked, setproto, requests; static unsigned reqsize;
static TUSBDeviceDescriptor dd;
static u8 conf[64]; static unsigned conflen, confat; static CUSBDevice *dev = (CUSBDevice *) (zero + 32768);
// ---- what Circle has round it
CUSBEndpoint *CUSBDevice::GetEndpoint0 (void) const { return (CUSBEndpoint *) zero; }
const TUSBDeviceDescriptor *CUSBDevice::GetDeviceDescriptor (void) const { return &dd; }
void CUSBDevice::LogWrite (TLogSeverity, const char *, ...) {}
void CUSBDevice::ConfigurationError (const char *) const {}
CString *CUSBDevice::GetName (TDeviceNameSelector) const { CString *p = new CString; p->Format ("ven%x-%x", dd.idVendor, dd.idProduct); return p; }
struct P { unsigned at; };
CUSBConfigurationParser::CUSBConfigurationParser (CUSBConfigurationParser *p) { ((P *) this)->at = p ? ((P *) p)->at : 0; }
CUSBConfigurationParser::~CUSBConfigurationParser (void) {}
const TUSBDescriptor *CUSBConfigurationParser::GetDescriptor (u8 t)
{
	unsigned &a = ((P *) this)->at;
	while ((a += conf[a]) < conflen) if (conf[a + 1] == t) return (TUSBDescriptor *) (conf + a);
	return 0;
}
const TUSBDescriptor *CUSBConfigurationParser::GetCurrentDescriptor (void) { return (TUSBDescriptor *) (conf + ((P *) this)->at); }
void CUSBConfigurationParser::Error (const char *) const {}
int CUSBHostController::GetDescriptor (CUSBEndpoint *, u8 t, u8, void *b, unsigned n, u8, u16)
{ asked++; if (desc_fails || t != 0x22) return -1; memcpy (b, desc, n < (unsigned) desclen ? n : desclen); return n < (unsigned) desclen ? n : desclen; }
int CUSBHostController::ControlMessage (CUSBEndpoint *, u8, u8 r, u16, u16, void *, u16) { if (r == 0x0b) setproto++; return 0; }
int CUSBHostController::Transfer (CUSBEndpoint *, void *, unsigned n, unsigned) { return n; }
static boolean submit (void *, CUSBRequest *p, unsigned) { requests++; reqsize = p->GetBufLen (); delete p; return TRUE; }
// an object of the class with a table of its own: its other virtual functions are not used here
static void *table[8] = { 0, 0, 0, 0, 0, (void *) submit }, *host[512] = { table };
CUSBHostController *CUSBDevice::GetHost (void) const { return (CUSBHostController *) host; }
CUSBEndpoint::CUSBEndpoint (CUSBDevice *, const TUSBEndpointDescriptor *) {}
CUSBEndpoint::~CUSBEndpoint (void) {}
CLogger *CLogger::Get (void) { return (CLogger *) zero; }
void CLogger::Write (const char *, TLogSeverity, const char *, ...) {}
CDeviceNameService *CDeviceNameService::Get (void) { return (CDeviceNameService *) zero; }
void CDeviceNameService::AddDevice (const char *, unsigned, CDevice *, boolean) {}
void CDeviceNameService::RemoveDevice (const char *, unsigned, boolean) {}
CTimer *CTimer::Get (void) { return (CTimer *) zero; }
CKernelOptions *CKernelOptions::Get (void) { return (CKernelOptions *) zero; }
boolean CUSBHostController::IsPlugAndPlay (void) const { return TRUE; }
boolean CUSBDevice::RemoveDevice (void) { return TRUE; }
unsigned CTimer::GetTicks (void) const { return 0; }
CUSBTouchScreenDevice::CUSBTouchScreenDevice (CUSBFunction *p) : CUSBHIDDevice (p) {}
CUSBTouchScreenDevice::~CUSBTouchScreenDevice (void) {}
boolean CUSBTouchScreenDevice::Configure (void) { return FALSE; }
void CUSBTouchScreenDevice::ReportHandler (const u8 *, unsigned) {}
CKeyboardBehaviour::CKeyboardBehaviour (void) {}
CKeyboardBehaviour::~CKeyboardBehaviour (void) {}
void CKeyboardBehaviour::KeyPressed (u8) {}
void CKeyboardBehaviour::KeyReleased (u8) {}
CKeyMap::CKeyMap (void) {}
CKeyMap::~CKeyMap (void) {}
void *CClassAllocator::Allocate (void) { return malloc (512); }
void CClassAllocator::Free (void *p) { free (p); }
CMouseBehaviour::CMouseBehaviour (void) {}
CMouseBehaviour::~CMouseBehaviour (void) {}
void CMouseBehaviour::MouseStatusChanged (unsigned, int, int, int) {}
void EnterCritical (unsigned) {} void LeaveCritical (void) {}

static u8 got[7]; static int calls;
static void keys (unsigned char m, const unsigned char k[6], void *) { got[0] = m; memcpy (got + 1, k, 6); calls++; }
static CUSBFunction *plug (int sub, int proto, unsigned mps, const u8 *d, int n, unsigned vid, unsigned cls)
{
	const u8 c[] = { 9, 4, 0, 0, 1, 3, (u8) sub, (u8) proto, 0,  9, 0x21, 0x11, 1, 0, 1, 0x22, (u8) n, (u8) (n >> 8),  7, 5, 0x81, 3, (u8) mps, 0, 10 };
	memcpy (conf, c, conflen = sizeof c);
	desc = d; desclen = n; dd.idVendor = vid; dd.idProduct = 1; dd.bDeviceClass = cls;
	desc_fails = asked = setproto = requests = calls = 0; memset (got, 0, 7);
	P parser = { 0 };
	return new CUSBFunction (dev, (CUSBConfigurationParser *) &parser);
}
static CUSBKeyboardDevice *start (CUSBFunction *f)
{
	CUSBKeyboardDevice *k = new CUSBKeyboardDevice (f);
	if (!k->Configure ()) { delete k; return 0; }
	k->RegisterKeyStatusHandlerRaw (keys, FALSE, 0);
	return k;
}
#define SEND(...) do { static const u8 r[] = { __VA_ARGS__ }; k->ReportHandler (r, sizeof r); } while (0)
#define GOT(...) do { static const u8 r[7] = { __VA_ARGS__ }; CHECK (!memcmp (got, r, 7)); } while (0)
static const u8 ard[] = { 5,1,9,6,0xa1,1,0x85,2,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,3,
	0x95,6,0x75,8,0x15,0,0x25,0x73,5,7,0x19,0,0x29,0x73,0x81,0,0xc0 };
static const u8 ardmouse[] = { 5,1,9,2,0xa1,1,9,1,0xa1,0,0x85,1,5,9,0x19,1,0x29,3,0x15,0,0x25,1,0x95,3,0x75,1,0x81,2,0x95,1,0x75,5,0x81,3,
	5,1,9,0x30,9,0x31,9,0x38,0x15,0x81,0x25,0x7f,0x75,8,0x95,3,0x81,6,0xc0,0xc0, 5,1,9,6,0xa1,1,0x85,2,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,3,
	0x95,6,0x75,8,0x15,0,0x25,0x73,5,7,0x19,0,0x29,0x73,0x81,0,0xc0 };
static const u8 boot[] = { 5,1,9,6,0xa1,1,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,
	0x95,5,0x75,1,5,8,0x19,1,0x29,5,0x91,2,0x95,1,0x75,3,0x91,1,0x95,6,0x75,8,0x15,0,0x25,0x65,5,7,0x19,0,0x29,0x65,0x81,0,0xc0 };
static const u8 nkro[] = { 5,1,9,6,0xa1,1,0x85,1,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x19,0,0x29,0x77,0x95,120,0x81,2,0xc0 };
static const u8 media[] = { 5,12,9,1,0xa1,1,0x85,3,0x15,0,0x26,0xff,3,0x19,0,0x2a,0xff,3,0x75,16,0x95,1,0x81,0,0xc0 };
static const u8 dragon[] = { 0x05,0x01,0x09,0x04,0xa1,0x01,0xa1,0x02,0x14,0x75,0x08,0x95,0x03,0x81,0x01,0x26,0xff,0x00,0x95,0x02,
	0x09,0x30,0x09,0x31,0x81,0x02,0x75,0x01,0x95,0x04,0x81,0x01,0x25,0x01,0x95,0x0a,0x05,0x09,0x19,0x01,0x29,0x0a,0x81,0x02,0x95,0x0a,0x81,0x01,0xc0,0xc0 };
static TGamePadState pad; static void padstat (unsigned, const TGamePadState *s) { pad = *s; }

int main (void)
{
	CUSBKeyboardDevice *k;
	// an ordinary keyboard: nothing new is asked, 8 bytes
	k = start (plug (1, 1, 8, boot, sizeof boot, 0x46d, 0)); CHECK (k && !asked && setproto == 1 && requests == 1 && reqsize == 8);
	SEND (2, 0, 4, 5, 0, 0, 0, 0); GOT (2, 4, 5); k->ReportHandler (0, 0); GOT (0); CHECK (calls == 2); delete k;
	// one with bigger packets that sends 8 bytes, or pads them to 16
	k = start (plug (1, 1, 16, boot, sizeof boot, 0x46d, 0)); CHECK (k && reqsize == 16);
	SEND (1, 0, 6, 0, 0, 0, 0, 0); GOT (1, 6); SEND (0, 0, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0); GOT (0, 4, 5);
	SEND (1, 0, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0); GOT (1, 6); delete k;
	// its descriptor cannot be read: still a boot keyboard
	{ CUSBFunction *f = plug (1, 1, 64, boot, sizeof boot, 0x46d, 0); desc_fails = 1; k = start (f); CHECK (k); SEND (0, 0, 9, 0, 0, 0, 0, 0); GOT (0, 9); delete k; }
	// a bit for every key, though it promises the boot protocol
	k = start (plug (1, 1, 32, nkro, sizeof nkro, 0x3434, 0)); CHECK (k && reqsize == 32);
	SEND (1, 2, 0x10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0); GOT (2, 4); SEND (0, 0, 5, 0, 0, 0, 0, 0); GOT (0, 5); delete k;
	// 8BitDo by another number, without a usable descriptor: ID 12
	k = start (plug (1, 1, 32, 0, 0, 0x2dc8, 0)); CHECK (k);
	SEND (12, 0, 0, 0, 0, 0x40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0); GOT (0, 0x1e); k->ReportHandler (0, 0); GOT (0); delete k;
	// HideLink: the report ID in front, as before
	{ static u8 d78[78]; CUSBFunction *f = plug (1, 1, 16, d78, 78, 0x1c59, 0); dd.idProduct = 0x99; k = start (f); CHECK (k && reqsize == 9 && !asked); SEND (1, 2, 0, 7, 0, 0, 0, 0, 0); GOT (2, 7); delete k; }
	// Arduino: found by the factory, and read
	for (int i = 0; i < 2; i++) {
		CUSBFunction *f = plug (0, 0, 64, i ? ardmouse : ard, i ? sizeof ardmouse : sizeof ard, 0x2341, 0xef);
		CUSBFunction *g = CUSBDeviceFactory::GetGenericHIDDevice (f); k = dynamic_cast<CUSBKeyboardDevice *> (g); CHECK (k);
		if (!k) continue;
		CHECK (k->Configure () && !setproto && reqsize == 64); k->RegisterKeyStatusHandlerRaw (keys, FALSE, 0);
		SEND (2, 2, 0, 4, 0, 0, 0, 0, 0x29); GOT (2, 4, 0x29); SEND (1, 0, 5, 5); GOT (2, 4, 0x29); SEND (2, 0, 0, 0, 0, 0, 0, 0, 0); GOT (0); CHECK (calls == 2); delete k;
	}
	// what was a mouse or a controller stays one; media keys are no keyboard
	CHECK (dynamic_cast<CUSBMouseDevice *> (CUSBDeviceFactory::GetGenericHIDDevice (plug (0, 0, 64, ardmouse, sizeof ardmouse, 0x46d, 0))));
	CHECK (!dynamic_cast<CUSBKeyboardDevice *> (CUSBDeviceFactory::GetGenericHIDDevice (plug (0, 0, 8, media, sizeof media, 0x46d, 0))));
	CHECK (!start (plug (0, 0, 8, ard, sizeof ard, 0x2341, 0)));		// its reports do not fit
	// DragonRise 0079:0011: all four directions, whatever its first report
	for (int first = 0; first < 256; first += 51) {
		CUSBGamePadStandardDevice *g = dynamic_cast<CUSBGamePadStandardDevice *> (CUSBDeviceFactory::GetGenericHIDDevice (plug (0, 0, 8, dragon, sizeof dragon, 0x79, 0))); CHECK (g && g->Configure ()); if (!g) break;
		g->RegisterStatusHandler (padstat);
		u8 r[8] = { 1, 0x7f, 0x7f, (u8) (first ? first : 1), 0x7f, 0x0f, 0, 0 }; g->ReportHandler (r, 8);
		static const u8 at[][2] = { { 127, 127 }, { 0, 127 }, { 255, 127 }, { 127, 0 }, { 127, 255 } };
		for (int i = 0; i < 5; i++) { r[3] = at[i][0]; r[4] = at[i][1]; r[5] = i == 1 ? 0x1f : 0x0f; g->ReportHandler (r, 8); CHECK (pad.naxes == 2 && pad.axes[0].value == at[i][0] && pad.axes[1].value == at[i][1] && pad.axes[0].minimum == 0 && pad.axes[0].maximum == 255 && pad.nbuttons == 10 && pad.buttons == (i == 1)); }
	}
	printf ("%s\n", bad ? "FAILED" : "keyboards: ok");
	return bad != 0;
}
