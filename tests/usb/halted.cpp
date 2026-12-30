// runs Circle's real xhciendpoint/xhciring/xhcicommandmanager against a small model of the controller
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define private public
#define protected public
#include <circle/usb/xhciendpoint.h>
#include <circle/usb/xhcidevice.h>
#include <circle/usb/xhciusbdevice.h>
#include <circle/usb/xhcicommandmanager.h>
#include <circle/usb/usbrequest.h>
#include <circle/usb/usbendpoint.h>
#include <circle/timer.h>
#include <circle/logger.h>
#undef private
#undef protected
static unsigned ticks; static int inirq, clears, bad;
static char dv[65536] __attribute__((aligned(64))), ud[65536] __attribute__((aligned(64))), mm[4096], tm[4096], lg[4096], ue[4096], is[4096];
static CXHCICommandManager *cm; static CXHCIEndpoint *ep;
// ---- model of one endpoint
static TXHCITRB *deq, *cmdq; static u32 dcs = 1, ccs = 1; static bool halted, rung, running = true; static int resets, setdeqs, wrongdb;
static TXHCITRB *follow (TXHCITRB *p, u32 &c) { if (((p->Control >> 10) & 63) == XHCI_TRB_TYPE_LINK) { if (p->Control & 2) c ^= 1; return (TXHCITRB *) XHCI_FROM_DMA (p->Parameter); } return p; }
CXHCIMMIOSpace *CXHCIDevice::GetMMIOSpace (void) { return (CXHCIMMIOSpace *) mm; }
CXHCICommandManager *CXHCIDevice::GetCommandManager (void) { return cm; }
void *CXHCIDevice::AllocateSharedMem (size_t n, size_t a, size_t) { void *p = aligned_alloc (4096, (n + 4095) & ~4095ul); memset (p, 0, n); return p; }
void CXHCIDevice::FreeSharedMem (void *) {}
u8 CXHCIUSBDevice::GetSlotID (void) const { return 1; }
void CXHCIUSBDevice::RegisterEndpoint (u8, CXHCIEndpoint *) {}
TXHCIDeviceContext *CXHCIUSBDevice::GetDeviceContext (void) { static char c[8192]; return (TXHCIDeviceContext *) c; }
TUSBSpeed CUSBDevice::GetSpeed (void) const { return USBSpeedFull; }
CUSBEndpoint *CUSBDevice::GetEndpoint0 (void) const { return 0; }
int CUSBHostController::ControlMessage (CUSBEndpoint *, u8 t, u8 r, u16, u16 i, void *, u16) { if (t != 2 || r != 1 || i != 0x82) bad++; clears++; return 0; }
void CXHCIMMIOSpace::op_write64 (u32, u64) {}
void CXHCIMMIOSpace::db_write32 (u32 slot, u32 v)
{
	if (slot) { if (halted) wrongdb++; else rung = true; return; }
	if (inirq) { printf ("command from an interrupt!\n"); exit (1); }
	for (;;) {
		cmdq = follow (cmdq, ccs); if ((cmdq->Control & 1) != ccs) return;
		int ty = (cmdq->Control >> 10) & 63, code = 1;
		if (ty == 14) { if (!halted) code = 19; else { halted = false; running = false; resets++; } }
		else if (ty == 16) { if (halted || running) code = 19; else { u64 q = cmdq->Parameter1 | (u64) cmdq->Parameter2 << 32; dcs = q & 1; deq = (TXHCITRB *) XHCI_FROM_DMA (q & ~15ull); setdeqs++; running = true; } }
		TXHCITRB *t = cmdq++; cm->CommandCompleted (t, code, 1);
	}
}
CTimer *CTimer::Get (void) { return (CTimer *) tm; }
unsigned CTimer::GetTicks (void) const { return ticks; }
CLogger *CLogger::Get (void) { return (CLogger *) lg; }
static int logs; void CLogger::Write (const char *, TLogSeverity, const char *, ...) { logs++; }
void EnterCritical (unsigned) {} void LeaveCritical (void) {}
extern "C" void CleanAndInvalidateDataCacheRange (u64, u64) {}
CUSBRequest::CUSBRequest (CUSBEndpoint *e, void *b, u32 n, TSetupData *) { memset ((void *) this, 0, sizeof *this); m_pEndpoint = e; m_pBuffer = b; m_nBufLen = n; }
CUSBRequest::~CUSBRequest (void) {}
CUSBEndpoint *CUSBRequest::GetEndpoint (void) const { return m_pEndpoint; }
void CUSBRequest::SetStatus (int s) { m_bStatus = s; } int CUSBRequest::GetStatus (void) const { return m_bStatus; }
void CUSBRequest::SetResultLen (u32 n) { m_nResultLen = n; } 
TSetupData *CUSBRequest::GetSetupData (void) { return 0; } void *CUSBRequest::GetBuffer (void) { return m_pBuffer; } u32 CUSBRequest::GetBufLen (void) const { return m_nBufLen; }
unsigned CUSBRequest::GetNumIsoPackets (void) const { return 0; } u16 CUSBRequest::GetIsoPacketSize (unsigned) const { return 0; }
void CUSBRequest::SetCompletionRoutine (TURBCompletionRoutine *r, void *p, void *c) { m_pCompletionRoutine = r; m_pCompletionParam = p; m_pCompletionContext = c; }
void CUSBRequest::CallCompletionRoutine (void) { (*m_pCompletionRoutine) (this, m_pCompletionParam, m_pCompletionContext); }
TEndpointType CUSBEndpoint::GetType (void) const { return EndpointTypeInterrupt; } u8 CUSBEndpoint::GetNumber (void) const { return 2; }
void *CUSBRequest::operator new (size_t n) { return malloc (n); } void CUSBRequest::operator delete (void *p, size_t) { free (p); }
u64 CBcmPCIeHostBridge::s_nDMAAddress[PCIE_BUS_NUM];
// ---- the mouse: the way CUSBHIDDevice asks again
static u8 buf[64]; static int good, failed, asked; static bool dead;
static void start (void);
static void done (CUSBRequest *u, void *, void *) { if (u->GetStatus ()) good++; else failed++; delete u; start (); }
static void start (void) { CUSBRequest *u = new CUSBRequest ((CUSBEndpoint *) ue, buf, 8); u->SetCompletionRoutine (done, 0, 0); asked++; if (!ep->TransferAsync (u, 0)) dead = true; }
static void frame (int code)		// the mouse has something to say
{
	if (halted || !rung || !running) return;
	deq = follow (deq, dcs); if ((deq->Control & 1) != dcs) { rung = false; return; }
	deq++;
	if (code != 1) { halted = true; rung = false; }
	inirq = 1; ep->TransferEvent (code, code == 1 ? 0 : 8); inirq = 0;
}
static void loop (void) {
#ifdef NEW
	CXHCIEndpoint::RecoverHalted ();
#endif
}
static int run (const char *n, int frames, int (*err) (int))
{
	int g = good, f = failed; for (int i = 0; i < frames; i++) { frame (err (i)); if (i % 10 == 9) ticks++; loop (); }
	int last = good; for (int i = 0; i < 4000; i++) { frame (1); if (i % 10 == 9) ticks++; loop (); }
	printf ("%-34s good %6d, errors %4d, moves at the end: %s, resets %d, clear %d, log lines %d%s\n", n, good - g, failed - f, good > last + 1000 ? "yes" : "NO", resets, clears, logs, bad || dead ? "  BAD" : ""); return good > last + 1000; }
int main (void)
{
	CXHCIDevice *d = (CXHCIDevice *) dv; cm = new CXHCICommandManager (d); cmdq = cm->m_CmdRing.GetFirstTRB ();
	TUSBEndpointDescriptor De = { 7, 5, 0x82, 3, 64, 10 };
	ep = new CXHCIEndpoint ((CXHCIUSBDevice *) ud, &De, d); deq = ep->GetTransferRing ()->GetFirstTRB (); start ();
	run ("no error", 5000, [] (int) { return 1; });
	run ("one split error (36)", 5000, [] (int i) { return i == 777 ? 36 : 1; });
	run ("one transaction error (4)", 5000, [] (int i) { return i == 100 ? 4 : 1; });
	run ("stall (6)", 5000, [] (int i) { return i == 100 ? 6 : 1; });
	run ("every 50th fails", 200000, [] (int i) { return i % 50 == 0 ? 36 : 1; });
	run ("30 seconds only errors", 30000, [] (int) { return 36; });
	run ("random", 300000, [] (int) { int r = rand () % 100; return r == 0 ? 36 : r == 1 ? 4 : r == 2 ? 3 : 1; });
	printf ("doorbells at a stopped endpoint: %d\n", wrongdb);
	delete ep; printf ("removed\n");
}
