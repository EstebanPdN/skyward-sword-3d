// The Wii's sound chip (rvl/AX): 96 samples every 3 ms, at 32000 a second. The game's own sound code sets the voices;
// here they are decoded, resampled and added up, on the third core. Reverb buses are not made yet.
// The game is asked every kVeces of those frames (6 ms), not every one: with sixty voices its answer alone took a whole
// core. Its own steps of 3 ms are made as long in gekko.py (kSonidoMs), and a change of volume spreads over the whole stretch.
#include "common.h"
#include "rvl/AI.h"
#include "rvl/AX.h"
#include "rvl/OS.h"
#include "nucleo.h"
#include <math.h>
#include <string.h>

extern "C" void swCine(s16 *lr, int n); // THPPlayer.cpp: adds the sound of a film
extern "C" const char *swForjaRun(void) __attribute__((weak));
extern "C" { volatile unsigned swSonidoPulsos; } // what all this has cost so far, for the log
namespace {
enum { kVoces = 64, kVeces = 2, kTrozo = 96 * kVeces };
struct Voz { // what the DSP keeps of each voice; the game sees it once per frame
    u32 en, fin, vuelve; bool corre, repite, flujo, mando; u16 formato;
    s16 coef[8][2]; s32 y1, y2; u32 ps, psV; s16 y1V, y2V;
    u32 paso, resto; s32 a, b;
    s32 vol, dVol; u32 mezcla, mezclaMando; s32 izq, dIzq, der, dDer, sur, dSur, m0, dM0;
    bool lpf, biq; s32 la0, lb0, ly, b0, b1, b2, a1, a2, x1, x2, v1, v2;
};
AXVPB voces[kVoces]; Voz dsp[kVoces]; bool cogida[kVoces];
AXFrameCallback *llamada; u16 maestro = 0x8000;
OSThread hilo; u8 pila[0x4000] __attribute__((aligned(8)));
struct Aux { AXAuxCallback f; void *x; } aux[3];

inline s32 recorta(s32 v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
template <int F> inline s32 lee(Voz &z) { // the next sample
    s32 v;
    if (F == 0) {
        if (!(z.en & 15)) { z.ps = *(const u8 *)(z.en >> 1); z.en += 2; }
        const u32 o = *(const u8 *)(z.en >> 1); const s32 n = s32((z.en & 1 ? o : o >> 4) << 28) >> 28; const s16 *c = z.coef[z.ps >> 4 & 7];
        v = recorta(((n << (z.ps & 15)) * 2048 + 1024 + c[0] * z.y1 + c[1] * z.y2) >> 11);
        z.y2 = z.y1; z.y1 = v;
    } else v = F == 10 ? *(const s16 *)(z.en * 2) : *(const s8 *)z.en * 256;
    if (z.en < z.fin) { ++z.en; return v; }
    z.en = z.vuelve; // Without a loop too: nw4r points it at its silence, and only knows that a sound has ended when it finds the voice there
    if (!z.repite) { z.corre = false; return v; }
    if (F == 0) { z.ps = z.psV; if (!z.flujo) z.y1 = z.y1V, z.y2 = z.y2V; }
    return v;
}
// Short static ADPCM loops can be read by dozens of voices at different
// rates. Decode the most heavily shared loop once, keeping the original
// decoder for streams, attacks and any non-matching predictor history.
struct Bucle {
    static constexpr unsigned limite = 32768; // nibbles, including frame headers
    Voz origen;
    u8 bytes[limite / 2 + 1];
    s16 pcm[limite];
    unsigned inicio, largo, usos;
    bool activo, desactivado;

    // Two header nibbles, fourteen samples. A cursor at the next header
    // points at the same sample as the first audio nibble of that frame.
    static unsigned indice(unsigned p) { return (p >> 4) * 14 + ((p & 15) >= 2 ? (p & 15) - 2 : 0); }
    static unsigned direccion(unsigned i) { return i / 14 * 16 + 2 + i % 14; }
    static bool candidata(const Voz &z) {
        const unsigned n = z.fin - z.vuelve;
        return z.corre && z.repite && !z.flujo && !z.formato && (z.vuelve & 15) >= 2 && (z.fin & 15) >= 2 &&
               n >= 512 && n < limite;
    }
    bool misma(const Voz &z) const {
        return z.vuelve == origen.vuelve && z.fin == origen.fin && z.psV == origen.psV &&
               z.y1V == origen.y1V && z.y2V == origen.y2V && !memcmp(z.coef, origen.coef, sizeof z.coef);
    }
    void prepara() {
        activo = false;
        if (desactivado) return;
        // Select by total source samples, once per mixer buffer. Do not
        // touch a cached pointer until a live voice owns that range again.
        const Voz *mejor = nullptr;
        unsigned peso = 8u << 16;
        for (int i = 0; i < kVoces; ++i) {
            const Voz &z = dsp[i];
            if (!candidata(z)) continue;
            unsigned suma = z.paso;
            for (int j = i + 1; j < kVoces; ++j)
                if (dsp[j].corre && dsp[j].vuelve == z.vuelve && dsp[j].fin == z.fin) suma += dsp[j].paso;
            if (suma > peso && suma > z.paso) peso = suma, mejor = &z;
        }
        if (!mejor) return;
        const Voz &z = *mejor;
        const u8 *p = (const u8 *)(z.vuelve >> 1);
        const unsigned n = (z.fin >> 1) - (z.vuelve >> 1) + 1;
        if (!largo || !misma(z) || memcmp(bytes, p, n)) {
            origen = z;
            memcpy(bytes, p, n);
            inicio = indice(z.vuelve);
            largo = indice(z.fin) + 1 - inicio;
            Voz v = z;
            v.en = z.vuelve; v.y1 = z.y1V; v.y2 = z.y2V; v.ps = z.psV;
            for (unsigned i = 0; i < largo; ++i) pcm[i] = s16(lee<0>(v));
        }
        activo = true;
    }
    unsigned predictor(unsigned i) const {
        const unsigned marco = direccion(inicio + i) >> 4;
        return marco == (origen.vuelve >> 4) ? origen.psV : bytes[(marco << 3) - (origen.vuelve >> 1)];
    }
    bool mezcla(Voz &z, s32 *t) {
        if (!activo || !candidata(z) || z.en < z.vuelve || z.en > z.fin || !misma(z)) return false;
        unsigned i = indice(z.en) - inicio;
        if (i >= largo || z.y1 != (i ? pcm[i-1] : z.y1V) || z.y2 != (i > 1 ? pcm[i-2] : i ? z.y1V : z.y2V) ||
            ((z.en & 15) && z.ps != predictor(i))) return false;
        bool avanzo = false;
        for (int k = 0; k < kTrozo; ++k) {
            z.resto += z.paso;
            const unsigned avanza = z.resto >> 16;
            z.resto &= 0xFFFF;
            if (avanza) {
                avanzo = true;
                i += avanza;
                if (i >= largo) i %= largo;
                const unsigned ultimo = i ? i - 1 : largo - 1;
                z.a = avanza == 1 ? z.b : pcm[ultimo ? ultimo - 1 : largo - 1];
                z.b = pcm[ultimo];
            }
            t[k] = z.a + ((z.b - z.a) * s32(z.resto >> 2) >> 14);
        }
        if (avanzo) {
            z.en = i ? direccion(inicio + i - 1) + 1 : z.vuelve;
            z.y1 = i ? pcm[i-1] : z.y1V;
            z.y2 = i > 1 ? pcm[i-2] : i ? z.y1V : z.y2V;
            z.ps = i ? predictor(i-1) : z.psV;
        }
        ++usos;
        return true;
    }
} bucle;

template <int F> int lineal(Voz &z, s32 *t) {
    int k = 0;
    for (; k < kTrozo; ++k) {
        for (z.resto += z.paso; z.resto >> 16; z.resto -= 0x10000) { if (!z.corre) return k; z.a = z.b; z.b = lee<F>(z); }
        t[k] = z.a + ((z.b - z.a) * s32(z.resto >> 2) >> 14);
    }
    return k;
}
int adpcm(Voz &z, s32 *t) {
    // On hardware, check occasional blocks against the exact old path, including
    // the cursor, history, fractional phase and both interpolation endpoints.
    if (swForjaRun && bucle.activo && (bucle.usos < 8 || !(bucle.usos & 1023))) {
        Voz original = z;
        if (bucle.mezcla(z, t)) {
            s32 referencia[kTrozo];
            const int n = lineal<0>(original, referencia);
            if (n != kTrozo || memcmp(referencia, t, sizeof referencia) ||
                original.en != z.en || original.ps != z.ps || original.y1 != z.y1 || original.y2 != z.y2 ||
                original.a != z.a || original.b != z.b || original.resto != z.resto) {
                bucle.activo = false; bucle.desactivado = true;
                z = original;
                memcpy(t, referencia, n * sizeof *t);
                OSReport("ADPCM: diferencia en bloque %u, cache desactivada\n", bucle.usos);
                return n;
            }
            if (bucle.usos == 8 || (bucle.usos & 16383) == 1)
                OSReport("ADPCM: bloque %u y estado iguales\n", bucle.usos);
            return n;
        }
        return lineal<0>(z, t);
    }
    return bucle.mezcla(z, t) ? kTrozo : lineal<0>(z, t);
}
void suma(Voz &z, s32 *lr) {
    static s32 t[kTrozo];
    const int n = z.formato == 0 ? adpcm(z, t) : z.formato == 10 ? lineal<10>(z, t) : lineal<25>(z, t);
    if (z.lpf) for (int k = 0; k < n; ++k) t[k] = z.ly = recorta((t[k] * z.la0 + z.ly * z.lb0) >> 15);
    if (z.biq) for (int k = 0; k < n; ++k) {
        const s32 x = t[k], y = recorta(s32((s64(x) * z.b0 + s64(z.x1) * z.b1 + s64(z.x2) * z.b2 + s64(z.v1) * z.a1 + s64(z.v2) * z.a2) >> 14));
        z.x2 = z.x1; z.x1 = x; z.v2 = z.v1; z.v1 = y; t[k] = y;
    }
    s32 i = 0, di = 0, d = 0, dd = 0; const bool rampa = z.mezcla & AX_MIXER_CTRL_DELTA;
    if (z.mezcla & AX_MIXER_CTRL_L) i = z.izq, di = rampa ? z.dIzq : 0;
    if (z.mezcla & AX_MIXER_CTRL_R) d = z.der, dd = rampa ? z.dDer : 0;
    if (z.mezcla & AX_MIXER_CTRL_S) { const s32 s = z.sur * 23170 >> 15; i += s; d += s; }
    if (z.mando && z.mezclaMando & AX_MIXER_CTRL_RMT_M0) i += z.m0, d += z.m0; // the remote's speaker is the console's
    if (i > 0xFFFF) i = 0xFFFF; if (d > 0xFFFF) d = 0xFFFF;
    if (!(z.dVol | di | dd)) { // most of the time: two constant gains
        const s32 gi = s32(u32(z.vol) * u32(i) >> 14), gd = s32(u32(z.vol) * u32(d) >> 14); // 1.0 is 1 << 16
        if (gi | gd) for (int k = 0; k < n; ++k) { const s32 v = t[k]; lr[2 * k] += s32(s64(gi) * v >> 16); lr[2 * k + 1] += s32(s64(gd) * v >> 16); }
        return;
    }
    s32 vol = z.vol << 8; const s32 dv = z.dVol * (256 / kVeces); i <<= 8; d <<= 8; di *= 256 / kVeces; dd *= 256 / kVeces;
    for (int k = 0; k < n; ++k) {
        const s32 s = recorta(t[k] * (vol >> 9) >> 14); vol += dv; if (vol < 0) vol = 0; if (vol > 0xFFFF00) vol = 0xFFFF00;
        lr[2 * k] += s * (i >> 8) >> 15; lr[2 * k + 1] += s * (d >> 8) >> 15; i += di; d += dd;
    }
    vol = z.vol + z.dVol * 96; z.vol = vol < 0 ? 0 : vol > 0xFFFF ? 0xFFFF : vol;
    if (rampa) z.izq = (z.izq + z.dIzq * 96) & 0xFFFF, z.der = (z.der + z.dDer * 96) & 0xFFFF;
}
#define DOS(a) (u32(a##Hi) << 16 | a##Lo)
void iguala(AXVPB &v, Voz &z) { // what the game changed goes to the DSP, the rest comes back
    AXPB &p = v.pb; u32 s = v.sync; if (s & AX_VPB_SYNC_FLAG_FULL_PB) { s = ~0u; memset(&z, 0, sizeof z); }
    v.sync = 0;
    if (s & AX_VPB_SYNC_FLAG_STATE) z.corre = p.state == AX_VOICE_RUN; else p.state = z.corre ? AX_VOICE_RUN : AX_VOICE_STOP;
    if (s & AX_VPB_SYNC_FLAG_TYPE) z.flujo = p.type == AX_VOICE_STREAM;
    if (s & AX_VPB_SYNC_FLAG_ADDR) z.formato = p.addr.format;
    if (s & (AX_VPB_SYNC_FLAG_ADDR | AX_VPB_SYNC_FLAG_ADDR_LOOP_FLAG)) z.repite = p.addr.loopFlag;
    if (s & (AX_VPB_SYNC_FLAG_ADDR | AX_VPB_SYNC_FLAG_ADDR_LOOP_ADDR)) z.vuelve = DOS(p.addr.loopAddress);
    if (s & (AX_VPB_SYNC_FLAG_ADDR | AX_VPB_SYNC_FLAG_ADDR_END_ADDR)) z.fin = DOS(p.addr.endAddress);
    if (s & (AX_VPB_SYNC_FLAG_ADDR | AX_VPB_SYNC_FLAG_ADDR_CURRENT_ADDR)) z.en = DOS(p.addr.currentAddress);
    else p.addr.currentAddressHi = z.en >> 16, p.addr.currentAddressLo = z.en;
    if (s & AX_VPB_SYNC_FLAG_ADPCM) { memcpy(z.coef, p.adpcm.a, sizeof z.coef); z.ps = p.adpcm.pred_scale; z.y1 = s16(p.adpcm.yn1); z.y2 = s16(p.adpcm.yn2); }
    if (s & AX_VPB_SYNC_FLAG_ADPCM_LOOP) z.psV = p.adpcmLoop.loop_pred_scale, z.y1V = p.adpcmLoop.loop_yn1, z.y2V = p.adpcmLoop.loop_yn2;
    if (s & (AX_VPB_SYNC_FLAG_SRC | AX_VPB_SYNC_FLAG_SRC_RATIO)) z.paso = DOS(p.src.ratio);
    if (s & AX_VPB_SYNC_FLAG_SRC) z.resto = p.src.currentAddressFrac, z.a = s16(p.src.last_samples[2]), z.b = s16(p.src.last_samples[3]);
    if (s & AX_VPB_SYNC_FLAG_VE) z.vol = p.ve.currentVolume; else p.ve.currentVolume = z.vol;
    if (s & (AX_VPB_SYNC_FLAG_VE | AX_VPB_SYNC_FLAG_VE_DELTA)) z.dVol = p.ve.currentDelta;
    if (s & AX_VPB_SYNC_FLAG_MIXER_CTRL) z.mezcla = p.mixerCtrl;
    if (s & AX_VPB_SYNC_FLAG_MIX) z.izq = p.mix.vL, z.dIzq = s16(p.mix.vDeltaL), z.der = p.mix.vR, z.dDer = s16(p.mix.vDeltaR), z.sur = p.mix.vS;
    if (s & AX_VPB_SYNC_FLAG_RMT_ON) z.mando = p.remote;
    if (s & AX_VPB_SYNC_FLAG_RMT_MIXER_CTRL) z.mezclaMando = p.rmtMixerCtrl;
    if (s & AX_VPB_SYNC_FLAG_RMT_MIX) z.m0 = p.rmtMix.vMain0;
    if (s & AX_VPB_SYNC_FLAG_LPF) z.lpf = p.lpf.on, z.ly = s16(p.lpf.yn1);
    if (s & (AX_VPB_SYNC_FLAG_LPF | AX_VPB_SYNC_FLAG_LPF_COEFS)) z.la0 = p.lpf.a0, z.lb0 = p.lpf.b0;
    if (s & AX_VPB_SYNC_FLAG_BIQUAD) z.biq = p.biquad.on, z.x1 = s16(p.biquad.xn1), z.x2 = s16(p.biquad.xn2), z.v1 = s16(p.biquad.yn1), z.v2 = s16(p.biquad.yn2);
    if (s & (AX_VPB_SYNC_FLAG_BIQUAD | AX_VPB_SYNC_FLAG_BIQUAD_COEFS)) z.b0 = s16(p.biquad.b0), z.b1 = s16(p.biquad.b1), z.b2 = s16(p.biquad.b2), z.a1 = s16(p.biquad.a1), z.a2 = s16(p.biquad.a2);
}
void *trabaja(void *) {
    static s32 lr[2 * kTrozo]; static s16 sal[2 * kTrozo];
    nucleo::abreSonido();
    for (;;) {
        const unsigned antes = unsigned(nucleo::pulsos());
        const BOOL s = OSDisableInterrupts();
        if (llamada) llamada();
        for (int i = 0; i < kVoces; ++i) if (cogida[i]) iguala(voces[i], dsp[i]); else dsp[i].corre = false;
        OSRestoreInterrupts(s);
        memset(lr, 0, sizeof lr);
        bucle.prepara();
        for (int i = 0; i < kVoces; ++i) if (dsp[i].corre) suma(dsp[i], lr);
        for (int k = 0; k < 2 * kTrozo; ++k) sal[k] = recorta(s32(s64(lr[k]) * maestro >> 15));
        swCine(sal, kTrozo);
        swSonidoPulsos += unsigned(nucleo::pulsos()) - antes;
        nucleo::suena(sal, kTrozo); // waits until there is room for more
    }
    return 0;
}
void limpia(AXVPB &v) { memset(&v.pb, 0, sizeof v.pb); v.pb.src.ratioHi = 1; v.sync = AX_VPB_SYNC_FLAG_FULL_PB; v.depop = 0; }
struct Seccion { BOOL antes; Seccion() : antes(OSDisableInterrupts()) {} ~Seccion() { OSRestoreInterrupts(antes); } };
} // namespace

extern "C" {
void AXInit(void) { if (hilo.stackBegin) return; for (int i = 0; i < kVoces; ++i) voces[i].index = i; OSCreateThread(&hilo, trabaja, 0, pila + sizeof pila, sizeof pila, 2, OS_THREAD_DETACHED); swNucleo(&hilo, 2); OSResumeThread(&hilo); }
void AXInitEx(u32) { AXInit(); }
s32 AXGetMaxVoices(void) { return kVoces; }
void AXSetMaxDspCycles(u32) {}
AXVPB *AXAcquireVoice(u32 prio, AXVoiceCallback f, u32 x) {
    Seccion s; int k = -1;
    for (int i = 0; i < kVoces && k < 0; ++i) if (!cogida[i]) k = i;
    if (k < 0) { // the least important one makes room
        for (int i = 0; i < kVoces; ++i) if (voces[i].priority < prio && (k < 0 || voces[i].priority < voces[k].priority)) k = i;
        if (k < 0) return 0;
        if (voces[k].callback) voces[k].callback(&voces[k]);
    }
    cogida[k] = true; AXVPB &v = voces[k]; v.priority = prio; v.callback = f; v.userContext = x; limpia(v);
    return &v;
}
void AXFreeVoice(AXVPB *v) { Seccion s; cogida[v->index] = false; v->callback = 0; limpia(*v); }
void AXSetVoicePriority(AXVPB *v, u32 prio) { v->priority = prio; }
void AXSetVoiceState(AXVPB *v, u16 e) { Seccion s; if (v->pb.state == e && !(v->sync & AX_VPB_SYNC_FLAG_STATE)) return; v->pb.state = e; v->sync |= AX_VPB_SYNC_FLAG_STATE; }
void AXSetVoiceAddr(AXVPB *v, AXPBADDR *a) { Seccion s; v->pb.addr = *a; v->sync = (v->sync & ~(0xFu << 11)) | AX_VPB_SYNC_FLAG_ADDR; }
void AXGetLpfCoefs(u16 f, u16 *a, u16 *b) {
    const f32 c = 2 - cosf(6.2831855f * f / 32000), r = (sqrtf(c * c - 1) - c) * -32768; *b = u16(r); *a = 0x7FFF - *b;
}
AXFrameCallback *AXRegisterCallback(AXFrameCallback *f) { Seccion s; AXFrameCallback *a = llamada; llamada = f; return a; }
void AXSetMode(u32) {}
void AXSetCompressor(BOOL) {}
void AXSetMasterVolume(u16 v) { maestro = v; }
void AXSetAuxAReturnVolume(u16) {}
void AXSetAuxBReturnVolume(u16) {}
void AXSetAuxCReturnVolume(u16) {}
#define BUS(L, n) void AXRegisterAux##L##Callback(AXAuxCallback f, void *x) { aux[n].f = f; aux[n].x = x; } void AXGetAux##L##Callback(AXAuxCallback *f, void **x) { *f = aux[n].f; *x = aux[n].x; }
BUS(A, 0) BUS(B, 1) BUS(C, 2)
}
