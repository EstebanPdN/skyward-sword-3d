// The rhythm of the screen (rvl/VI). The picture itself is the renderer's business.
#include "rvl/OS.h"
#include "rvl/VI.h"
#include "nucleo.h"
static OSThread hilo; static u8 pila[0x2000] __attribute__((aligned(8)));
static OSThreadQueue espera; static volatile s32 cuenta; static void *imagen, *siguiente;
static VIRetraceCallback antes, despues;
static void *late(void *) {
    for (;;) {
        nucleo::vblank();
        const BOOL s = OSDisableInterrupts();
        ++cuenta;
        if (antes) antes(cuenta);
        imagen = siguiente;
        if (despues) despues(cuenta);
        OSWakeupThread(&espera);
        OSRestoreInterrupts(s);
    }
    return 0;
}
extern "C" {
void VIInit(void) {
    if (hilo.stackBegin) return;
    OSCreateThread(&hilo, late, 0, pila + sizeof pila, sizeof pila, 0, OS_THREAD_DETACHED);
    OSResumeThread(&hilo);
}
void VIWaitForRetrace(void) { const BOOL s = OSDisableInterrupts(); const s32 n = cuenta; while (n == cuenta) OSSleepThread(&espera); OSRestoreInterrupts(s); }
VIRetraceCallback VISetPreRetraceCallback(VIRetraceCallback f) { const BOOL s = OSDisableInterrupts(); VIRetraceCallback a = antes; antes = f; OSRestoreInterrupts(s); return a; }
VIRetraceCallback VISetPostRetraceCallback(VIRetraceCallback f) { const BOOL s = OSDisableInterrupts(); VIRetraceCallback a = despues; despues = f; OSRestoreInterrupts(s); return a; }
s32 VIGetRetraceCount(void) { return cuenta; }
VITvFormat VIGetTvFormat(void) { return VI_TV_FMT_NTSC; }
int VIGetDTVStatus() { return 1; }
void VISetNextFrameBuffer(void *p) { siguiente = p; }
void *VIGetCurrentFrameBuffer() { return imagen; }
void VIConfigure(const GXRenderModeObj *) {}
void VIFlush() {}
void VISetBlack(BOOL negro) { nucleo::apaga(negro); }
int VIEnableDimming(int) { return 1; }
}
