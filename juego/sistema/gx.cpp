// GX: registers BP, CP and XF go straight to the copies of gpu/gpu.cpp. Vertices, lists and copies of the picture are written
// as the Wii's commands to a queue in memory, and so is every register that comes after them until gpu.cpp has read it.
#include "common.h"
#include "rvl/GX.h"
#include "rvl/OS.h"
#include "../gpu/cola.h"
#include "port/imagen.hpp"
#include <math.h>
#include <string.h>

extern "C" {

// ---- Textures: the same fields as the Wii's object, with the whole address ----
struct Tex { u32 modo, lod, tam; void *datos; u32 usuario, formato, tlut; u8 mip, sesgo, bordes, aniso; };
typedef char CabeTex[sizeof(Tex) == 32 ? 1 : -1];
static inline Tex &t(const GXTexObj *o) { return *(Tex *)o; }
// Images converted on the Mac: the object is the image's record (port/imagen.hpp). A texture of a BRRES gives the record
// itself where the Wii had the texels, so whoever makes an object from it gets one of those.
static inline const native::Image *nativa(const void *im) { const auto *i = (const native::Image *)im; return im && !((u32)im & 3) && i->reserved1 == port::imagen::kMarca ? i : 0; }
static inline native::Image *n(const GXTexObj *o) { return port::imagen::es(*o) ? &port::imagen::de(*(GXTexObj *)o) : 0; }
static inline void filtros(native::Image &i, u32 mi, u32 ma) { if (mi < 2 && !i.maxLevel && i.levels > 1) mi = 5; port::imagen::filtra(i, mi, ma); } // Smaller levels the disc does not have are always used
void GXInitTexObj(GXTexObj *o, void *im, u16 w, u16 h, GXTexFmt f, GXTexWrapMode s, GXTexWrapMode r, u8 mip) {
    if (const native::Image *i = nativa(im)) { port::imagen::pon(*o, *i); n(o)->maxLevel = 0; port::imagen::repite(*n(o), s, r); filtros(*n(o), mip ? 5 : 1, 1); return; }
    Tex &x = t(o); memset(&x, 0, sizeof x);
    x.modo = u32(s) | u32(r) << 2 | GX_LINEAR << 4 | (mip ? GX_LIN_MIP_LIN : GX_LINEAR) << 5; x.tam = (w - 1) | (h - 1) << 10; x.datos = im; x.formato = f; x.mip = mip;
}
void GXInitTexObjCI(GXTexObj *o, void *im, u16 w, u16 h, GXCITexFmt f, GXTexWrapMode s, GXTexWrapMode r, u8 mip, u32 tl) { GXInitTexObj(o, im, w, h, GXTexFmt(f), s, r, mip); if (!n(o)) t(o).tlut = tl; }
void GXInitTexObjTlut(GXTexObj *o, u32 tl) { if (!n(o)) t(o).tlut = tl; }
void GXInitTexObjLOD(GXTexObj *o, GXTexFilter mi, GXTexFilter ma, f32 a, f32 b, f32 c, u8 clamp, u8 edge, GXAnisotropy an) {
    if (native::Image *i = n(o)) { port::imagen::niveles(*i, a, b, c); filtros(*i, mi, ma); return; }
    Tex &x = t(o); x.modo = (x.modo & 0xF) | (ma & 1) << 4 | (mi & 7) << 5; x.lod = u32(a * 16) | u32(b * 16) << 8; x.sesgo = u8(s8(c * 32)); x.bordes = clamp | edge << 1; x.aniso = an;
}
void GXInitTexObjFilter(GXTexObj *o, GXTexFilter mi, GXTexFilter ma) { if (native::Image *i = n(o)) { filtros(*i, mi, ma); return; } t(o).modo = (t(o).modo & 0xF) | (ma & 1) << 4 | (mi & 7) << 5; }
void GXInitTexObjWrapMode(GXTexObj *o, GXTexWrapMode s, GXTexWrapMode r) { if (native::Image *i = n(o)) { port::imagen::repite(*i, s, r); return; } t(o).modo = (t(o).modo & ~0xFu) | s | r << 2; }
u16 GXGetTexObjWidth(const GXTexObj *o) { if (n(o)) return n(o)->width; return (t(o).tam & 0x3FF) + 1; }
u16 GXGetTexObjHeight(const GXTexObj *o) { if (n(o)) return n(o)->height; return (t(o).tam >> 10 & 0x3FF) + 1; }
GXTexFmt GXGetTexObjFmt(const GXTexObj *o) { if (n(o)) return GX_TF_RGBA8; return GXTexFmt(t(o).formato); }
GXBool GXGetTexObjMipMap(const GXTexObj *o) { if (n(o)) return n(o)->minFilter > 1; return t(o).mip; }
GXTexWrapMode GXGetTexObjWrapS(const GXTexObj *o) { if (n(o)) return GXTexWrapMode(n(o)->wrapS); return GXTexWrapMode(t(o).modo & 3); }
GXTexWrapMode GXGetTexObjWrapT(const GXTexObj *o) { if (n(o)) return GXTexWrapMode(n(o)->wrapT); return GXTexWrapMode(t(o).modo >> 2 & 3); }
GXTexFilter GXGetTexObjMinFilt(const GXTexObj *o) { if (n(o)) return GXTexFilter(n(o)->minFilter); return GXTexFilter(t(o).modo >> 5 & 7); }
GXTexFilter GXGetTexObjMagFilt(const GXTexObj *o) { if (n(o)) return GXTexFilter(n(o)->magFilter); return GXTexFilter(t(o).modo >> 4 & 1); }
u32 GXGetTexObjTlut(const GXTexObj *o) { if (n(o)) return 0; return t(o).tlut; }
void *GXGetTexObjData(const GXTexObj *o) { return n(o) ? (void *)n(o) : t(o).datos; }
void GXGetTexObjAll(const GXTexObj *o, void **im, u16 *w, u16 *h, GXTexFmt *f, GXTexWrapMode *s, GXTexWrapMode *r, u8 *mip) {
    *im = GXGetTexObjData(o); *w = GXGetTexObjWidth(o); *h = GXGetTexObjHeight(o); *f = GXGetTexObjFmt(o); *s = GXGetTexObjWrapS(o); *r = GXGetTexObjWrapT(o); *mip = GXGetTexObjMipMap(o);
}
void GXGetTexObjLODAll(const GXTexObj *o, GXTexFilter *mi, GXTexFilter *ma, f32 *a, f32 *b, f32 *c, u8 *clamp, u8 *edge, GXAnisotropy *an) {
    if (const native::Image *i = n(o)) { *mi = GXTexFilter(i->minFilter); *ma = GXTexFilter(i->magFilter); *a = i->minLevel / 8.0f; *b = i->maxLevel / 8.0f; *c = i->levelBias / 100.0f; *clamp = *edge = 0; *an = GX_ANISO_1; return; }
    const Tex &x = t(o); *mi = GXGetTexObjMinFilt(o); *ma = GXGetTexObjMagFilt(o); *a = (x.lod & 0xFF) / 16.0f; *b = (x.lod >> 8 & 0xFF) / 16.0f; *c = s8(x.sesgo) / 32.0f; *clamp = x.bordes & 1; *edge = x.bordes >> 1; *an = GXAnisotropy(x.aniso);
}
struct Tlut { void *datos; u32 formato; u16 n, r; };
void GXInitTlutObj(GXTlutObj *o, void *d, GXTlutFmt f, u16 n) { Tlut &x = *(Tlut *)o; x.datos = d; x.formato = f; x.n = n; x.r = 0; }
u32 GXGetTexBufferSize(u16 w, u16 h, u32 f, GXBool mip, u8 niveles) {
    u32 bw = 4, bh = 4, bytes = 32, total = 0;
    switch (f & 0xF) { case 0: case 8: case 14: bw = 8; bh = 8; break; case 1: case 2: case 9: bw = 8; bh = 4; break; case 6: bytes = 64; break; default: break; }
    for (u32 i = 0; i < (mip ? niveles : 1u); i++) {
        total += (w + bw - 1) / bw * ((h + bh - 1) / bh) * bytes;
        if (w == 1 && h == 1) break;
        w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1;
    }
    return total;
}

// ---- Lights ----
static inline GXLightObjImpl &l(const GXLightObj *o) { return *(GXLightObjImpl *)o; }
void GXInitLightAttn(GXLightObj *o, f32 a, f32 b, f32 c, f32 d, f32 e, f32 f) { GXInitLightAttnA(o, a, b, c); GXInitLightAttnK(o, d, e, f); }
void GXInitLightAttnA(GXLightObj *o, f32 a, f32 b, f32 c) { l(o).aa = a; l(o).ab = b; l(o).ac = c; }
void GXInitLightAttnK(GXLightObj *o, f32 a, f32 b, f32 c) { l(o).ka = a; l(o).kb = b; l(o).kc = c; }
void GXInitLightSpot(GXLightObj *o, f32 grados, GXSpotFn fn) {
    if (grados <= 0 || grados > 90) fn = GX_SP_OFF;
    const f32 c = cosf(grados * 3.1415927f / 180); f32 d;
    switch (fn) {
    case GX_SP_FLAT: GXInitLightAttnA(o, -1000 * c, 1000, 0); break;
    case GX_SP_COS: GXInitLightAttnA(o, -c / (1 - c), 1 / (1 - c), 0); break;
    case GX_SP_COS2: GXInitLightAttnA(o, 0, -c / (1 - c), 1 / (1 - c)); break;
    case GX_SP_SHARP: d = (1 - c) * (1 - c); GXInitLightAttnA(o, c * (c - 2) / d, 2 / d, -1 / d); break;
    case GX_SP_RING1: d = (1 - c) * (1 - c); GXInitLightAttnA(o, -4 * c / d, 4 * (1 + c) / d, -4 / d); break;
    case GX_SP_RING2: d = (1 - c) * (1 - c); GXInitLightAttnA(o, 1 - 2 * c * c / d, 4 * c / d, -2 / d); break;
    default: GXInitLightAttnA(o, 1, 0, 0);
    }
}
void GXInitLightDistAttn(GXLightObj *o, f32 dist, f32 brillo, GXDistAttnFn fn) {
    if (dist < 0 || brillo <= 0 || brillo >= 1) fn = GX_DA_OFF;
    switch (fn) {
    case GX_DA_GENTLE: GXInitLightAttnK(o, 1, (1 - brillo) / (brillo * dist), 0); break;
    case GX_DA_MEDIUM: GXInitLightAttnK(o, 1, 0.5f * (1 - brillo) / (brillo * dist), 0.5f * (1 - brillo) / (brillo * dist * dist)); break;
    case GX_DA_STEEP: GXInitLightAttnK(o, 1, 0, (1 - brillo) / (brillo * dist * dist)); break;
    default: GXInitLightAttnK(o, 1, 0, 0);
    }
}
void GXInitLightPos(GXLightObj *o, f32 x, f32 y, f32 z) { l(o).posX = x; l(o).posY = y; l(o).posZ = z; }
void GXGetLightPos(const GXLightObj *o, f32 *x, f32 *y, f32 *z) { *x = l(o).posX; *y = l(o).posY; *z = l(o).posZ; }
void GXInitLightDir(GXLightObj *o, f32 x, f32 y, f32 z) { l(o).dirX = -x; l(o).dirY = -y; l(o).dirZ = -z; }
void GXGetLightDir(const GXLightObj *o, f32 *x, f32 *y, f32 *z) { *x = -l(o).dirX; *y = -l(o).dirY; *z = -l(o).dirZ; }
void GXInitSpecularDir(GXLightObj *o, f32 x, f32 y, f32 z) {
    const f32 hx = -x, hy = -y, hz = 1 - z, n = 1 / sqrtf(hx * hx + hy * hy + hz * hz);
    l(o).dirX = hx * n; l(o).dirY = hy * n; l(o).dirZ = hz * n; l(o).posX = -x * 1048576.0f; l(o).posY = -y * 1048576.0f; l(o).posZ = -z * 1048576.0f;
}
void GXInitLightColor(GXLightObj *o, GXColor c) { l(o).color = c; }

// ---- The queue ----
static u8 cola[0x80000] __attribute__((aligned(32)));
u8 *sw_cola = cola; static u8 *tope = cola + sizeof cola - 0x10000, *guardada, *lista;
}
SwTubo sw_tubo;
extern "C" {
static u32 bp[256], canal[4], colores[4], vcd[2], vat[8][3], matidx[2], ntex, ncol; // what was written last
static u8 tlutf[32]; static GXPixelFmt pixf; static GXZFmt16 zf;
static u32 cambia(u32 v, int pos, int n, u32 x) { const u32 m = ((1u << n) - 1) << pos; return (v & ~m) | (x << pos & m); }
// Who still draws with GX, for the tours: each one makes the reader go through what is queued. In play there should be none.
static struct { u32 de, veces; } conGX[24];
static void cuenta(u32 de) { for (auto &q : conGX) if (q.de == de || !q.de) { q.de = de; ++q.veces; return; } }
void swQuienDibuja(bool di) { for (auto &q : conGX) { if (q.de && di) OSReport("dibuja con GX: %08lx %lu veces\n", q.de, q.veces); q.de = q.veces = 0; } }
bool swHayDibujo; // something in the queue draws or copies: what the game draws by itself comes after it. Registers can wait.
void swVacia(void) { // the queue is read to its end; nothing in it is drawn later
    if (guardada) return;
    swHayDibujo = false;
    if (sw_cola != cola) { swColaLee(cola, sw_cola); sw_cola = cola; }
}
static inline void cabe(u32 n = 0) { if (sw_cola + n > tope && !guardada) { swVacia(); if (cola + n > tope) OSPanic(__FILE__, __LINE__, "un dibujo de %u bytes", unsigned(n)); } }
static inline bool directo(void) { return sw_cola == cola; } // nothing waits, and no list is being written
static void colaBP(u32 r, u32 v) { cabe(); WGPIPE.c = 0x61; WGPIPE.ui = u32(r << 24 | v); }
static inline void BP(u32 r, u32 v) { bp[r] = v &= 0xFFFFFF; if (directo()) swBp(r << 24 | v); else colaBP(r, v); }
static void CP(u32 r, u32 v) { if (directo()) { swCp(r, v); return; } cabe(); WGPIPE.c = 0x08; WGPIPE.c = r; WGPIPE.ui = v; }
static void XFn(u32 r, const void *v, int n) { if (directo()) { swXf(r, v, n); return; } cabe(); WGPIPE.c = 0x10; WGPIPE.ui = u32((n - 1) << 16 | r); for (int i = 0; i < n; i++) WGPIPE.ui = ((const u32 *)v)[i]; }
static inline void XF(u32 r, u32 v) { XFn(r, &v, 1); }
static inline u32 dir24(const void *p) { const u32 a = u32(p); return (a >= 0x30000000 ? a - 0x20000000 : a) >> 5; } // linear memory of a .3dsx; that of a CIA is below. Back again: direccion (gpu.cpp)
static inline u32 suelto(f32 f) { u32 x; memcpy(&x, &f, 4); return x; }

void GXBeginDisplayList(void *p, u32) { guardada = sw_cola; sw_cola = lista = (u8 *)p; }
u32 GXEndDisplayList(void) { while ((sw_cola - lista) & 31) *sw_cola++ = 0; const u32 n = sw_cola - lista; sw_cola = guardada; guardada = 0; return n; }
void GXCallDisplayList(void *p, u32 n) { if (!n) return; cabe(); swHayDibujo = true; cuenta(u32(__builtin_return_address(0))); WGPIPE.c = 0x40; WGPIPE.p = p; WGPIPE.ui = n; }
void GXFlush(void) {}
void GXAbortFrame(void) { if (!guardada) sw_cola = cola; }
void GXPixModeSync(void) {}
void GXSetMisc(UNKWORD, UNKWORD) {}
GXFifoObj *GXInit(void *p, u32) {
    static const f32 uno[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    XFn(60 * 4, uno, 12); XFn(0x500 + 61 * 4, uno, 12);
    for (int i = 0; i < 4; i++) { bp[0xF6 + 2 * i] = 0x4; bp[0xF7 + 2 * i] = 0xE; }
    BP(0x41, 0x18 | 1 << 8); BP(0x40, 0x17); BP(0xF3, 0x3F0000); BP(0x59, 171 | 171 << 10);
    return (GXFifoObj *)p;
}
typedef void (*Fin)(void);
static Fin fin;
void GXDrawDone(void) { swVacia(); }

// ---- Vertices ----
static void escribeVcd(void) { CP(0x50, vcd[0]); CP(0x60, vcd[1]); }
static void ponVcd(GXAttr a, u32 t) {
    if (a <= GX_VA_TEX7MTXIDX) vcd[0] = cambia(vcd[0], a, 1, t != 0);
    else if (a <= GX_VA_CLR1) vcd[0] = cambia(vcd[0], 9 + 2 * (a - GX_VA_POS), 2, t);
    else if (a <= GX_VA_TEX7) vcd[1] = cambia(vcd[1], 2 * (a - GX_VA_TEX0), 2, t);
    else if (a == GX_VA_NBT) vcd[0] = cambia(vcd[0], 11, 2, t);
}
void GXSetVtxDesc(GXAttr a, GXAttrType t) { ponVcd(a, t); escribeVcd(); }
void GXSetVtxDescv(const GXVtxDescList *l) { for (; l->attr != GX_VA_NULL; ++l) ponVcd(l->attr, l->type); escribeVcd(); }
void GXClearVtxDesc(void) { vcd[0] = 1 << 9; vcd[1] = 0; escribeVcd(); }
void GXGetVtxDesc(GXAttr a, GXAttrType *t) { *t = GXAttrType(a <= GX_VA_TEX7MTXIDX ? vcd[0] >> a & 1 : a <= GX_VA_CLR1 ? vcd[0] >> (9 + 2 * (a - GX_VA_POS)) & 3 : a <= GX_VA_TEX7 ? vcd[1] >> 2 * (a - GX_VA_TEX0) & 3 : 0); }
void GXGetVtxDescv(GXVtxDescList *l) { for (int a = 0; a <= GX_VA_TEX7; ++a, ++l) { l->attr = GXAttr(a); GXGetVtxDesc(l->attr, &l->type); } l->attr = GX_VA_NULL; }
static const u8 kSitioT[8][3] = {{0, 21, 0}, {1, 0, 0}, {1, 9, 0}, {1, 18, 0}, {1, 27, 1}, {2, 5, 0}, {2, 14, 0}, {2, 23, 0}}; // word, count and type; the fifth's shift is in the next word
static void ponVat(u32 f, GXAttr a, u32 cuenta, u32 tipo, u32 fr) {
    u32 *v = vat[f];
    switch (a) {
    case GX_VA_POS: v[0] = cambia(v[0], 0, 9, cuenta | tipo << 1 | fr << 4); break;
    case GX_VA_NRM: case GX_VA_NBT: v[0] = cambia(v[0], 9, 4, (cuenta != GX_NRM_XYZ) | tipo << 1); v[0] = cambia(v[0], 31, 1, cuenta == GX_NRM_NBT3); break;
    case GX_VA_CLR0: v[0] = cambia(v[0], 13, 4, cuenta | tipo << 1); break;
    case GX_VA_CLR1: v[0] = cambia(v[0], 17, 4, cuenta | tipo << 1); break;
    default:
        if (a < GX_VA_TEX0 || a > GX_VA_TEX7) break;
        { const u8 *s = kSitioT[a - GX_VA_TEX0]; v[s[0]] = cambia(v[s[0]], s[1], 4, cuenta | tipo << 1); if (s[2]) v[2] = cambia(v[2], 0, 5, fr); else v[s[0]] = cambia(v[s[0]], s[1] + 4, 5, fr); }
    }
}
static void escribeVat(u32 f) { vat[f][0] |= 1u << 30; vat[f][1] |= 1u << 31; for (int i = 0; i < 3; i++) CP(0x70 + 0x10 * i + f, vat[f][i]); }
void GXSetVtxAttrFmt(GXVtxFmt f, GXAttr a, GXCompCnt c, GXCompType t, u8 s) { ponVat(f, a, c, t, s); escribeVat(f); }
void GXSetVtxAttrFmtv(GXVtxFmt f, const GXVtxAttrFmtList *l) { for (; l->attr != GX_VA_NULL; ++l) ponVat(f, l->attr, *(const u32 *)&l->compCnt, *(const u32 *)&l->compType, l->shift); escribeVat(f); }
void GXSetArray(GXAttr a, const void *p, u8 n) { const u32 i = a - GX_VA_POS; CP(0xA0 + i, u32(p)); CP(0xB0 + i, n); }
void GXInvalidateVtxCache(void) {}
void GXBegin(GXPrimitive p, GXVtxFmt f, u16 n) {
    static const u8 kTam[8] = {1, 1, 2, 2, 4, 4, 4, 4}, kColor[8] = {2, 3, 4, 2, 3, 4, 4, 4};
    u32 t = 0; const u32 *v = vat[f];
    for (int i = 0; i < 9; i++) t += vcd[0] >> i & 1;
    #define PARTE(d, directo) { const u32 q = (d) & 3; t += q == 1 ? (directo) : q == 0 ? 0 : q - 1; }
    PARTE(vcd[0] >> 9, (2 + (v[0] & 1)) * kTam[v[0] >> 1 & 7]) PARTE(vcd[0] >> 11, (v[0] >> 9 & 1 ? 9 : 3) * kTam[v[0] >> 10 & 7]) PARTE(vcd[0] >> 13, kColor[v[0] >> 14 & 7]) PARTE(vcd[0] >> 15, kColor[v[0] >> 18 & 7])
    for (int i = 0; i < 8; i++) { const u8 *s = kSitioT[i]; const u32 x = v[s[0]] >> s[1]; PARTE(vcd[1] >> 2 * i, (1 + (x & 1)) * kTam[x >> 1 & 7]) }
    cabe(n * t + 16); swHayDibujo = true; cuenta(u32(__builtin_return_address(0))); WGPIPE.c = p | f; WGPIPE.us = n;
}

// ---- Coordinates and colours made by the transform unit ----
static void escribeMatidx(void) { CP(0x30, matidx[0]); CP(0x40, matidx[1]); XFn(0x1018, matidx, 2); }
void GXSetCurrentMtx(u32 id) { matidx[0] = cambia(matidx[0], 0, 6, id); escribeMatidx(); }
void GXSetTexCoordGen2(GXTexCoordID id, GXTexGenType tipo, GXTexGenSrc src, u32 mtx, GXBool normal, u32 dual) {
    u32 fila = 5, forma = 0, v = 0;
    switch (src) {
    case GX_TG_POS: fila = 0; forma = 1; break; case GX_TG_NRM: fila = 1; forma = 1; break; case GX_TG_BINRM: fila = 3; forma = 1; break; case GX_TG_TANGENT: fila = 4; forma = 1; break;
    case GX_TG_COLOR0: case GX_TG_COLOR1: fila = 2; break;
    default: if (src >= GX_TG_TEX0 && src <= GX_TG_TEX7) fila = 5 + src - GX_TG_TEX0;
    }
    if (tipo == GX_TG_MTX2x4 || tipo == GX_TG_MTX3x4) v = (tipo == GX_TG_MTX3x4) << 1 | forma << 2 | fila << 7;
    else if (tipo == GX_TG_SRTG) v = 2 << 7 | (src == GX_TG_COLOR0 ? 2 : 3) << 4;
    else v = forma << 2 | 1 << 4 | fila << 7 | u32(src - GX_TG_TEXCOORD0) << 12 | u32(tipo - GX_TG_BUMP0) << 15;
    XF(0x1040 + id, v); XF(0x1050 + id, (dual - 64) & 0x3F | u32(normal != 0) << 8);
    if (id < 4) matidx[0] = cambia(matidx[0], 6 + 6 * id, 6, mtx); else matidx[1] = cambia(matidx[1], 6 * (id - 4), 6, mtx);
    escribeMatidx();
}
void GXSetNumTexGens(u8 n) { ntex = n; XF(0x103F, n); BP(0, cambia(bp[0], 0, 4, n)); }
void GXSetNumChans(u8 n) { ncol = n; XF(0x1009, n); BP(0, cambia(bp[0], 4, 3, n)); }
static void color(int base, GXChannelID c, GXColor k) {
    const int i = c == GX_COLOR0 || c == GX_ALPHA0 || c == GX_COLOR0A0 ? 0 : 1; u32 &v = colores[base + i];
    const u32 rgb = u32(k.r) << 24 | u32(k.g) << 16 | u32(k.b) << 8;
    if (c == GX_COLOR0 || c == GX_COLOR1) v = rgb | (v & 0xFF); else if (c == GX_ALPHA0 || c == GX_ALPHA1) v = (v & ~0xFFu) | k.a; else v = rgb | k.a;
    XF(0x100A + base + i, v);
}
void GXSetChanAmbColor(GXChannelID c, GXColor k) { color(0, c, k); }
void GXSetChanMatColor(GXChannelID c, GXColor k) { color(2, c, k); }
void GXSetChanCtrl(GXChannelID c, GXBool luz, GXColorSrc amb, GXColorSrc mat, GXLightID luces, GXDiffuseFn dif, GXAttnFn at) {
    const u32 l = luces, v = u32(mat) | u32(luz != 0) << 1 | (l & 15) << 2 | u32(amb) << 6 | u32(at == GX_AF_SPEC ? GX_DF_NONE : dif) << 7 | u32(at != GX_AF_NONE) << 9 | u32(at != GX_AF_SPEC) << 10 | (l >> 4 & 15) << 11;
    static const u8 kCanal[6] = {0, 1, 2, 3, 0, 1};
    if (c > GX_COLOR1A1) return;
    XF(0x100E + kCanal[c], v); if (c >= GX_COLOR0A0) XF(0x1010 + kCanal[c], v);
}
void GXLoadLightObjImm(const GXLightObj *o, GXLightID id) {
    u32 v[16] = {0, 0, 0}, i = 0; while (i < 7 && !(id >> i & 1)) ++i;
    const GXLightObjImpl &x = *(const GXLightObjImpl *)o; v[3] = u32(x.color.r) << 24 | u32(x.color.g) << 16 | u32(x.color.b) << 8 | x.color.a;
    memcpy(v + 4, &x.aa, 48); XFn(0x600 + 0x10 * i, v, 16);
}

// ---- Matrices ----
void GXLoadPosMtxImm(const Mtx m, u32 id) { XFn(id * 4, m, 12); }
void GXLoadPosMtxIndx(u16 i, u32 id) { cabe(); WGPIPE.c = 0x20; WGPIPE.ui = u32(i) << 16 | 11 << 12 | id * 4; }
void GXLoadNrmMtxImm(const Mtx m, u32 id) { f32 v[9]; for (int i = 0; i < 9; i++) v[i] = m[i / 3][i % 3]; XFn(0x400 + id * 3, v, 9); }
void GXLoadNrmMtxIndx3x3(u16 i, u32 id) { cabe(); WGPIPE.c = 0x28; WGPIPE.ui = u32(i) << 16 | 8 << 12 | (0x400 + id * 3); }
void GXLoadTexMtxImm(const f32 m[][4], u32 id, GXTexMtxType t) { XFn(id >= 64 ? 0x500 + (id - 64) * 4 : id * 4, m, t == GX_MTX2x4 ? 8 : 12); }

// ---- Pixels ----
void GXSetCullMode(GXCullMode m) { BP(0, cambia(bp[0], 14, 2, m == GX_CULL_FRONT ? 2 : m == GX_CULL_BACK ? 1 : m)); }
void GXGetCullMode(GXCullMode *m) { const u32 v = bp[0] >> 14 & 3; *m = GXCullMode(v == 1 ? 2 : v == 2 ? 1 : v); }
void GXSetCoPlanar(GXBool) {}
void GXSetLineWidth(u8 n, u32 o) { BP(0x22, cambia(cambia(bp[0x22], 0, 8, n), 16, 3, o)); }
void GXSetPointSize(u8 n, u32 o) { BP(0x22, cambia(cambia(bp[0x22], 8, 8, n), 19, 3, o)); }
void GXEnableTexOffsets(GXTexCoordID, GXBool, GXBool) {}
void GXSetBlendMode(GXBlendMode m, GXBlendFactor s, GXBlendFactor d, GXLogicOp op) {
    BP(0x41, (bp[0x41] & 0x1C) | (m == GX_BM_BLEND || m == GX_BM_SUBTRACT) | (m == GX_BM_LOGIC) << 1 | u32(d) << 5 | u32(s) << 8 | (m == GX_BM_SUBTRACT) << 11 | u32(op) << 12);
}
void GXSetColorUpdate(GXBool b) { BP(0x41, cambia(bp[0x41], 3, 1, b)); }
void GXSetAlphaUpdate(GXBool b) { BP(0x41, cambia(bp[0x41], 4, 1, b)); }
void GXSetDither(GXBool b) { BP(0x41, cambia(bp[0x41], 2, 1, b)); }
void GXGetColorUpdate(GXBool *b) { *b = bp[0x41] >> 3 & 1; }
void GXGetAlphaUpdate(GXBool *b) { *b = bp[0x41] >> 4 & 1; }
void GXGetDither(GXBool *b) { *b = bp[0x41] >> 2 & 1; }
void GXSetZMode(GXBool prueba, GXCompare f, GXBool escribe) { BP(0x40, (prueba != 0) | u32(f) << 1 | u32(escribe != 0) << 4); }
void GXSetZCompLoc(GXBool antes) { BP(0x43, cambia(bp[0x43], 6, 1, antes)); }
void GXSetPixelFmt(GXPixelFmt p, GXZFmt16 z) { pixf = p; zf = z; }
void GXGetPixelFmt(GXPixelFmt *p, GXZFmt16 *z) { *p = pixf; *z = zf; }
void GXSetDstAlpha(GXBool si, u8 a) { BP(0x42, a | u32(si != 0) << 8); }
void GXSetAlphaCompare(GXCompare a, u8 ra, GXAlphaOp op, GXCompare b, u8 rb) { BP(0xF3, ra | u32(rb) << 8 | u32(a) << 16 | u32(b) << 19 | u32(op) << 22); }
void GXSetZTexture(UNKWORD, GXTexFmt, u32) {}
void GXPeekZ(u16, u16, u32 *z) { *z = 0xFFFFFF; }
void GXSetFog(GXFogType t, GXColor c, f32 a, f32 b, f32 n, f32 f) { // a command of ours: the hardware's numbers cannot be turned back
    if (directo()) { const u8 k[3] = {c.r, c.g, c.b}; const f32 v[4] = {a, b, n, f}; swNiebla(t, k, v); return; }
    cabe(); WGPIPE.c = kOrdenPropia; WGPIPE.c = kNiebla; WGPIPE.c = t; WGPIPE.c = c.r; WGPIPE.c = c.g; WGPIPE.c = c.b; WGPIPE.f = a; WGPIPE.f = b; WGPIPE.f = n; WGPIPE.f = f;
}
void GXInitFogAdjTable(GXFogAdjTable *t, u16, const Mtx44) { memset(t, 0, sizeof *t); }
void GXSetFogRangeAdj(GXBool, u16, const GXFogAdjTable *) {}

// ---- Colour stages ----
void GXSetNumTevStages(u8 n) { BP(0, cambia(bp[0], 10, 4, n - 1)); }
void GXSetNumIndStages(u8 n) { BP(0, cambia(bp[0], 16, 3, n)); }
void GXSetTevColorIn(GXTevStageID s, GXTevColorArg a, GXTevColorArg b, GXTevColorArg c, GXTevColorArg d) { BP(0xC0 + 2 * s, (bp[0xC0 + 2 * s] & 0xFF0000) | a << 12 | b << 8 | c << 4 | d); }
void GXSetTevAlphaIn(GXTevStageID s, GXTevAlphaArg a, GXTevAlphaArg b, GXTevAlphaArg c, GXTevAlphaArg d) { BP(0xC1 + 2 * s, (bp[0xC1 + 2 * s] & 0xFF000F) | a << 13 | b << 10 | c << 7 | d << 4); }
static void cuenta_(u32 r, u32 op, u32 sesgo, u32 escala, u32 corta, u32 a) {
    if (op > 1) { escala = op >> 1 & 3; sesgo = 3; }
    BP(r, (bp[r] & 0xFFFF) | sesgo << 16 | (op & 1) << 18 | u32(corta != 0) << 19 | escala << 20 | a << 22);
}
void GXSetTevColorOp(GXTevStageID s, GXTevOp op, GXTevBias b, GXTevScale e, u8 c, GXTevRegID r) { cuenta_(0xC0 + 2 * s, op, b, e, c, r); }
void GXSetTevAlphaOp(GXTevStageID s, GXTevOp op, GXTevBias b, GXTevScale e, u8 c, GXTevRegID r) { cuenta_(0xC1 + 2 * s, op, b, e, c, r); }
void GXSetTevOp(GXTevStageID s, UNKWORD modo) {
    const GXTevColorArg c = s ? GX_CC_CPREV : GX_CC_RASC; const GXTevAlphaArg a = s ? GX_CA_APREV : GX_CA_RASA;
    switch (modo) {
    case GX_MODULATE: GXSetTevColorIn(s, GX_CC_ZERO, GX_CC_TEXC, c, GX_CC_ZERO); GXSetTevAlphaIn(s, GX_CA_ZERO, GX_CA_TEXA, a, GX_CA_ZERO); break;
    case GX_DECAL: GXSetTevColorIn(s, c, GX_CC_TEXC, GX_CC_TEXA, GX_CC_ZERO); GXSetTevAlphaIn(s, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, a); break;
    case GX_BLEND: GXSetTevColorIn(s, c, GX_CC_ONE, GX_CC_TEXC, GX_CC_ZERO); GXSetTevAlphaIn(s, GX_CA_ZERO, GX_CA_TEXA, a, GX_CA_ZERO); break;
    case GX_REPLACE: GXSetTevColorIn(s, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC); GXSetTevAlphaIn(s, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA); break;
    default: GXSetTevColorIn(s, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, c); GXSetTevAlphaIn(s, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, a);
    }
    GXSetTevColorOp(s, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV); GXSetTevAlphaOp(s, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, 1, GX_TEVPREV);
}
static void registro(u32 id, u32 tipo, u32 r, u32 g, u32 b, u32 a) { BP(0xE0 + 2 * id, (r & 0x7FF) | (a & 0x7FF) << 12 | tipo << 23); BP(0xE1 + 2 * id, (b & 0x7FF) | (g & 0x7FF) << 12 | tipo << 23); }
void GXSetTevColor(GXTevRegID id, GXColor c) { registro(id, 0, c.r, c.g, c.b, c.a); }
void GXSetTevColorS10(GXTevRegID id, GXColorS10 c) { registro(id, 0, c.r, c.g, c.b, c.a); }
void GXSetTevKColor(GXTevKColorID id, GXColor c) { registro(id, 1, c.r, c.g, c.b, c.a); }
void GXSetTevKColorSel(GXTevStageID s, GXTevKColorSel k) { const u32 r = 0xF6 + s / 2; BP(r, cambia(bp[r], s & 1 ? 14 : 4, 5, k)); }
void GXSetTevKAlphaSel(GXTevStageID s, GXTevKAlphaSel k) { const u32 r = 0xF6 + s / 2; BP(r, cambia(bp[r], s & 1 ? 19 : 9, 5, k)); }
void GXSetTevSwapMode(GXTevStageID s, GXTevSwapSel ras, GXTevSwapSel tex) { const u32 r = 0xC1 + 2 * s; BP(r, cambia(bp[r], 0, 4, ras | tex << 2)); }
void GXSetTevSwapModeTable(GXTevSwapSel t, GXTevColorChan r, GXTevColorChan g, GXTevColorChan b, GXTevColorChan a) { const u32 q = 0xF6 + 2 * t; BP(q, cambia(bp[q], 0, 4, r | g << 2)); BP(q + 1, cambia(bp[q + 1], 0, 4, b | a << 2)); }
void GXSetTevOrder(GXTevStageID s, GXTexCoordID c, GXTexMapID m, GXChannelID k) {
    static const u8 kCanal[9] = {0, 1, 0, 1, 0, 1, 7, 5, 6};
    const bool hay = m < 8 && c < 8; const u32 r = 0x28 + s / 2, v = (m < 8 ? m : 0) | (c < 8 ? c : 0) << 3 | u32(hay) << 6 | (u32(k) < 9 ? kCanal[k] : 7) << 7;
    BP(r, cambia(bp[r], s & 1 ? 12 : 0, 10, v));
}

// ---- Bent coordinates ----
void GXSetTevIndirect(GXTevStageID s, GXIndTexStageID i, GXIndTexFormat f, GXIndTexBiasSel b, GXIndTexMtxID m, GXIndTexWrap ws, GXIndTexWrap wt, GXBool mas, GXBool lod, GXIndTexAlphaSel a) {
    BP(0x10 + s, i | f << 2 | b << 4 | a << 7 | m << 9 | ws << 13 | wt << 16 | u32(lod != 0) << 19 | u32(mas != 0) << 20);
}
void GXSetTevDirect(GXTevStageID s) { BP(0x10 + s, 0); }
void GXSetTevIndWarp(GXTevStageID s, GXIndTexStageID i, GXBool signo, GXBool solo, GXIndTexMtxID m) { const GXIndTexWrap w = solo ? GX_ITW_0 : GX_ITW_OFF; GXSetTevIndirect(s, i, GX_ITF_8, signo ? GX_ITB_STU : GX_ITB_NONE, m, w, w, GX_FALSE, GX_FALSE, GX_ITBA_OFF); }
void GXSetTevIndTile(GXTevStageID s, GXIndTexStageID i, u16, u16, u16, u16, GXIndTexFormat f, GXIndTexMtxID m, GXIndTexBiasSel b, GXIndTexAlphaSel a) { GXSetTevIndirect(s, i, f, b, m, GX_ITW_OFF, GX_ITW_OFF, GX_FALSE, GX_FALSE, a); }
void GXSetIndTexMtx(GXIndTexMtxID id, const f32 o[2][3], s8 esc) {
    const u32 i = id >= GX_ITM_T0 ? id - GX_ITM_T0 : id >= GX_ITM_S0 ? id - GX_ITM_S0 : id - GX_ITM_0, e = u32(esc + 17);
    for (int k = 0; k < 3; k++) BP(0x06 + 3 * i + k, (u32(s32(o[0][k] * 1024)) & 0x7FF) | (u32(s32(o[1][k] * 1024)) & 0x7FF) << 11 | (e >> 2 * k & 3) << 22);
}
void GXSetIndTexCoordScale(GXIndTexStageID i, GXIndTexScale s, GXIndTexScale t) { const u32 r = 0x25 + i / 2; BP(r, cambia(bp[r], i & 1 ? 8 : 0, 8, s | t << 4)); }
void GXSetIndTexOrder(GXIndTexStageID i, GXTexCoordID c, GXTexMapID m) { BP(0x27, cambia(bp[0x27], 6 * i, 6, (m & 7) | (c & 7) << 3)); }
void __GXSetIndirectMask(u32) {}

// ---- Textures: 0x80 and 0xA0 as on the Wii; the second image word holds the whole format ----
static const u8 kUnidad[8] = {0, 1, 2, 3, 0x20, 0x21, 0x22, 0x23};
void GXLoadTexObj(const GXTexObj *o, GXTexMapID m) {
    if (m > GX_TEXMAP7) return;
    if (const native::Image *i = n(o)) { // Whole, with the address of its pixels: the object may change before this is read
        native::Image c = *i; c.data = s32(port::imagen::pixeles(*i)); if (directo()) { swNativa(m, &c); return; }
        cabe(); WGPIPE.c = kOrdenPropia; WGPIPE.c = kImagen; WGPIPE.c = m; for (u32 k = 0; k < 8; k++) WGPIPE.ui = ((const u32 *)&c)[k]; return;
    }
    const Tex &x = t(o); const u32 u = kUnidad[m];
    BP(0x80 + u, (x.modo & 0xFF) | u32(x.sesgo) << 9); BP(0x84 + u, x.lod);
    BP(0x88 + u, x.tam); BP(0x8C + u, x.formato | u32(x.mip != 0) << 8);
    BP(0x98 + u, (x.tlut & 31) | u32(tlutf[x.tlut & 31]) << 10); BP(0x94 + u, dir24(x.datos));
}
// A texture of the game as an image of the PICA, for this step: false, there is none.
void swImagenGx(void *im, const void *datos, u32 tam, u32 formato, u32 modo, u32 lod, s32 sesgo, u32 mip);
bool swImagenDe(const GXTexObj *o, void *im) {
    const Tex &x = t(o); if (!x.datos) return false;
    swImagenGx(im, x.datos, x.tam, x.formato, x.modo, x.lod, s8(x.sesgo), x.mip); return ((native::Image *)im)->data != 0;
}
void GXLoadTlut(GXTlutObj *o, u32 id) { const Tlut &x = *(const Tlut *)o; tlutf[id & 31] = u8(x.formato); BP(0x64, dir24(x.datos)); BP(0x65, (id & 31) | u32(x.n) << 5); }
void GXInvalidateTexAll(void) {}
void GXInitTexCacheRegion(GXTexRegion *, GXBool, u32, u32, u32, u32) {}
void GXInitTlutRegion(GXTlutRegion *, u32, u32) {}
GXTexRegionCallback GXSetTexRegionCallback(GXTexRegionCallback) { return 0; }
GXTlutRegionCallback GXSetTlutRegionCallback(GXTlutRegionCallback) { return 0; }
void GXSetTexCoordScaleManually(GXTexCoordID, GXBool, u16, u16) {}
void GXSetTexCoordBias(GXTexCoordID, GXBool, GXBool) {}

// ---- Copies of the picture ----
void GXSetCopyClear(GXColor c, u32 z) { BP(0x4F, c.r | u32(c.a) << 8); BP(0x50, c.b | u32(c.g) << 8); BP(0x51, z); }
void GXSetCopyFilter(u8, const u8[12][2], u8, const u8[7]) {}
void GXSetCopyClamp(int) {}
struct Origen { u32 a, b; void pon(u32 x, u32 y, u32 w, u32 h) { a = x | y << 10, b = (w - 1) | (h - 1) << 10; } void sale() const { BP(0x49, a); BP(0x4A, b); } };
static Origen aPantalla = {0, 639 | 455 << 10}, aTextura = {0, 639 | 455 << 10}; // Two rectangles, each written with its own kind of copy
void GXSetDispCopySrc(u16 x, u16 y, u16 w, u16 h) { aPantalla.pon(x, y, w, h); }
void GXSetDispCopyDst(u16, u16) {}
u32 GXSetDispCopyYScale(f32 e) { return u32(((aPantalla.b >> 10) + 1) * e); }
static u32 texDst;
void GXSetTexCopySrc(u16 x, u16 y, u16 w, u16 h) { aTextura.pon(x, y, w, h); }
void GXSetTexCopyDst(u16 w, u16 h, GXTexFmt f, u8 mitad) { texDst = u32(f) << 3 | u32(mitad != 0) << 9; BP(0x4D, w | u32(h) << 12); }
void GXCopyTex(void *p, GXBool limpia) { aTextura.sale(); BP(0x4B, dir24(p)); swHayDibujo = true; colaBP(0x52, texDst << 1 | u32(limpia != 0) << 11 | u32(texDst >> 9 & 1) << 13); }
void GXCopyDisp(void *, GXBool limpia) { aPantalla.sale(); colaBP(0x52, u32(limpia != 0) << 11 | 1 << 14); swVacia(); }

// ---- Projection and viewport ----
static f32 proy[7], vista[6] = {0, 0, 640, 456, 0, 1}; static u32 tijera[4];
static void escribeProy(void) { u32 v[7]; for (int i = 0; i < 6; i++) v[i] = suelto(proy[1 + i]); v[6] = u32(proy[0]); XFn(0x1020, v, 7); }
void GXSetProjection(const Mtx44 m, GXProjectionType tipo) {
    proy[0] = tipo; proy[1] = m[0][0]; proy[3] = m[1][1]; proy[5] = m[2][2]; proy[6] = m[2][3];
    if (tipo == GX_ORTHOGRAPHIC) { proy[2] = m[0][3]; proy[4] = m[1][3]; } else { proy[2] = m[0][2]; proy[4] = m[1][2]; }
    escribeProy();
}
void GXSetProjectionv(const f32 p[7]) { memcpy(proy, p, sizeof proy); escribeProy(); }
void GXGetProjectionv(f32 p[7]) { memcpy(p, proy, sizeof proy); }
void GXSetViewport(f32 x, f32 y, f32 w, f32 h, f32 n, f32 f) {
    vista[0] = x; vista[1] = y; vista[2] = w; vista[3] = h; vista[4] = n; vista[5] = f;
    const f32 v[6] = {w / 2, -h / 2, 16777215.0f * (f - n), 342 + x + w / 2, 342 + y + h / 2, 16777215.0f * f}; XFn(0x101A, v, 6);
}
void GXSetViewportJitter(f32 x, f32 y, f32 w, f32 h, f32 n, f32 f, u32 campo) { GXSetViewport(x, campo ? y : y - 0.5f, w, h, n, f); }
void GXGetViewportv(f32 v[6]) { memcpy(v, vista, sizeof vista); }
void GXSetScissor(u32 x, u32 y, u32 w, u32 h) { tijera[0] = x; tijera[1] = y; tijera[2] = w; tijera[3] = h; BP(0x20, (y + 342) | (x + 342) << 12); BP(0x21, (y + h + 341) | (x + w + 341) << 12); }
void GXGetScissor(u32 *x, u32 *y, u32 *w, u32 *h) { *x = tijera[0]; *y = tijera[1]; *w = tijera[2]; *h = tijera[3]; }
void GXSetScissorBoxOffset(s32 x, s32 y) { BP(0x59, (u32(x + 342) >> 1 & 0x3FF) | (u32(y + 342) >> 1 & 0x3FF) << 10); }
void GXSetClipMode(GXClipMode) {}
f32 GXGetYScaleFactor(u16 efb, u16 xfb) { return f32(xfb) / efb; }
u16 GXGetNumXfbLines(u16 efb, f32 s) { return u16(efb * s); }

void GXSetDrawDoneCallback(void *cb) { fin = Fin(cb); }
void GXSetDrawDone(void) { swVacia(); if (fin) fin(); }
static OSThread *hilo;
OSThread *GXGetCurrentGXThread(void) { return hilo; }
OSThread *GXSetCurrentGXThread(void) { OSThread *a = hilo; hilo = OSGetCurrentThread(); return a; }

} // extern "C"
