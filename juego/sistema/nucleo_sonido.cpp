// The mixed sound, to the speakers. Without the DSP's program on the card there is silence, at the same rhythm.
#include <3ds.h>
#include <string.h>
#include "nucleo.h"
#include "recorrido.h"
namespace nucleo {
static const int kBuferes = 4, kLargo = 384; // 48 ms in all
static ndspWaveBuf bufer[kBuferes]; static s16 *datos; static int cual, lleno; static bool hay; static LightEvent libre;
static volatile int pedido, hecho, trozo = 1; static LightEvent va, viene; static volatile bool listo; // of a tour that goes fast, in samples
static void avisado(void *) { LightEvent_Signal(&libre); }
bool abreSonido() {
    LightEvent_Init(&libre, RESET_ONESHOT); LightEvent_Init(&va, RESET_ONESHOT); LightEvent_Init(&viene, RESET_ONESHOT); listo = true;
    if (R_FAILED(ndspInit())) return false;
    datos = (s16 *)linearAlloc(kBuferes * kLargo * 4); if (!datos) { ndspExit(); return false; }
    memset(datos, 0, kBuferes * kLargo * 4);
    ndspSetOutputMode(NDSP_OUTPUT_STEREO); ndspChnReset(0); ndspChnSetInterp(0, NDSP_INTERP_LINEAR); ndspChnSetRate(0, 32000); ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    for (int i = 0; i < kBuferes; ++i) { bufer[i].data_pcm16 = datos + i * kLargo * 2; bufer[i].nsamples = kLargo; bufer[i].status = NDSP_WBUF_DONE; }
    ndspSetCallback(avisado, 0);
    return hay = true;
}
void suena(const short *lr, int n) {
    trozo = n; if (swRapido) { // nobody hears it, but who asks whether a sound has ended gets the answer of the same step as at the right speed
        while (swRapido && !cerrando && pedido - hecho < n) LightEvent_Signal(&viene), LightEvent_WaitTimeout(&va, 5000000);
        hecho = hecho + n; return;
    }
    if (!hay) { svcSleepThread(n * 31250ll); return; }
    ndspWaveBuf &b = bufer[cual];
    // The mixer has higher priority than the sound sequencer on core 2.
    // If mixing takes an entire buffer it never has to wait for NDSP, so
    // the sequencer cannot release its game lock. Give it a slice without
    // dropping samples. Leave normal playback and the initial fill alone.
    static int seguidos;
    while (!cerrando && (b.status == NDSP_WBUF_QUEUED || b.status == NDSP_WBUF_PLAYING)) {
        seguidos = 0;
        LightEvent_WaitTimeout(&libre, 20000000);
    }
    if (cerrando) { svcSleepThread(n * 31250ll); return; } // on the way out nobody plays them any more
    memcpy(b.data_pcm16 + lleno * 2, lr, n * 4); lleno += n;
    if (lleno < kLargo) return;
    lleno = 0; cual = (cual + 1) % kBuferes; DSP_FlushDataCache(b.data_pcm16, kLargo * 4); ndspChnWaveBufAdd(0, &b);
    if (++seguidos > kBuferes) { seguidos = kBuferes; svcSleepThread(350000); }
}
}
extern "C" void swSonidoPaso(void) { // the game's thread; it waits for what the step before asked for
    using namespace nucleo; static int resto; if (!listo) return;
    while (swRapido && !cerrando && pedido - hecho >= trozo) LightEvent_WaitTimeout(&viene, 5000000);
    resto += 32000; pedido = pedido + resto / 30; resto %= 30; LightEvent_Signal(&va);
}
