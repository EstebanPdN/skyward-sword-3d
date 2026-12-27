// luces_cpu.inc: las esferas de luz (32 x 32) que la Wii pintaba con su GPU y copiaba a una imagen, hechas por el procesador.
// Cada punto es una dirección vista desde la cámara: color = ambiente + suma de (sombra .. luz) según el degradado de cada luz.
// Va dentro de eggLightTexture.cpp (lo mete gekko.py). En cada paso solo se apunta la receta de cada esfera; se pinta cuando
// algo se dibuja con ella (swPuntos, lo llama gpu/texturas.cpp) o alguien mira sus puntos (port::efecto), y solo si cambia.
#include "port/efecto.hpp"
#include "m/m3d/m3d.h"
#include "egg/gfx/eggLightManager.h"
#include <arm_acle.h>
extern "C" { extern volatile unsigned swPasos; void swEsfera(const void *donde, int lado, const void *cual, unsigned version); }
namespace EGG {
namespace {
enum { LADO = 32, MAX_ESFERAS = 24, MAX_LUCES = 9, MAX_RAMPAS = 32 };
struct LuzHecha { f32 v[3]; u8 color[3], sombra[3], degradado, version; };
struct Receta { LuzHecha luz[MAX_LUCES]; u8 ambiente[3], tipo, luces, lado; };
struct Esfera {
    const LightTexture *de;
    Receta receta;
    bool mezcla;                     // Otra la oscurece: cuál (o -1), cuánto de 256, y cómo era entonces
    s16 otra, cuanto;
    u32 versionOtra, version, pintada;
    u32 puntos[LADO * LADO];         // Como los lee la PICA: cuadros de 8 x 8 desde la fila de abajo, rojo en el byte alto
};
Esfera sEsferas[MAX_ESFERAS];
u32 sVersiones;
u8 sDegradados[NUM_CPU_TEX][65][3], sVersion[NUM_CPU_TEX];
bool sLeidos[NUM_CPU_TEX];
int acota(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
const u8 (*degradado(int i))[3] {
    if (!sLeidos[i]) {
        for (int x = 0; x < 64; x++) { GXColor c = sCpuTexArray[i]->getColor(x, 0); sDegradados[i][x][0] = c.r, sDegradados[i][x][1] = c.g, sDegradados[i][x][2] = c.b; }
        for (int k = 0; k < 3; k++) sDegradados[i][64][k] = sDegradados[i][0][k];
        sLeidos[i] = true;
    }
    return sDegradados[i];
}
// Un degradado por el color de una luz, en 256 pasos. En cada palabra, dos números de 16 bits con cuatro de fracción: rojo y
// azul, verde y nada. La cámara gira en cada paso, pero estos colores duran, y varias esferas usan los mismos.
struct alignas(8) Rampa { s16 tono[3]; u8 degradado, version; u32 paso[256][2], usada; };
Rampa sRampas[MAX_RAMPAS];
const u32 (*rampa(const LuzHecha &l))[2] {
    static u32 uso;
    const s16 tono[3] = {s16(l.color[0] - l.sombra[0]), s16(l.color[1] - l.sombra[1]), s16(l.color[2] - l.sombra[2])};
    Rampa *r = sRampas;
    for (Rampa &x : sRampas) {
        if (x.usada && x.degradado == l.degradado && x.version == l.version && x.tono[0] == tono[0] && x.tono[1] == tono[1] && x.tono[2] == tono[2]) { x.usada = ++uso; return x.paso; }
        if (x.usada < r->usada) r = &x;
    }
    const u8 (*g)[3] = degradado(l.degradado);
    for (int j = 0; j < 256; j++) {
        const int i = j >> 2, f = (j & 3) * 64; int c[3];
        for (int k = 0; k < 3; k++) c[k] = tono[k] * (g[i][k] * (256 - f) + g[i + 1][k] * f) / (255 * 16);
        r->paso[j][0] = u32(c[0]) << 16 | (c[2] & 0xFFFF), r->paso[j][1] = u32(c[1]) << 16;
    }
    memcpy(r->tono, tono, sizeof tono); r->degradado = l.degradado, r->version = l.version, r->usada = ++uso;
    return r->paso;
}
// El sitio de un punto de la columna x y la fila y, contada desde arriba.
inline int sitioDe(int x, int y, int n) { static const u8 kSalto[8] = {0, 1, 4, 5, 16, 17, 20, 21}; y = n - 1 - y; return ((y >> 3) * (n >> 3) + (x >> 3)) * 64 + kSalto[x & 7] + 2 * kSalto[y & 7]; }
u32 sNormales[LADO * LADO][2];       // x e y; z y un 1: medias palabras, para multiplicar de dos en dos
void hazNormales(int n) {
    static int hechas; if (hechas == n) return;
    hechas = n; const f32 r = n / 2;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const f32 a = x + 0.5f - r, b = -(y + 0.5f - r), q = r * r - (a * a + b * b), c = q > 0 ? __builtin_sqrtf(q) : 0, m = 127 / __builtin_sqrtf(a * a + b * b + c * c);
        u32 *d = sNormales[sitioDe(x, y, n)]; d[0] = u32(int(b * m)) << 16 | (int(a * m) & 0xFFFF), d[1] = 1 << 16 | (int(c * m) & 0xFFFF);
    }
}
inline u32 junta(int alto, int bajo) { return u32(alto) << 16 | (bajo & 0xFFFF); }
// Lo que tienen en común los puntos de una esfera: el color sin luces, y de cada luz hacia dónde mira y su degradado.
struct Focos { u32 base[2]; struct { u32 giro[2]; const u32 (*rampa)[2]; } luz[MAX_LUCES]; };
// Pinta puntos seguidos con L luces. Es lo que más se repite: mil puntos por esfera, y con la cámara en marcha cambian todas.
template <int L> void trozo(const u32 (*normal)[2], u32 *sale, const u32 *fin, const Focos *f) {
    __asm__ volatile(
        "1:  ldmia   %[normal]!, {r4, r5}\n"
        "    ldmia   %[f]!, {r6, r7}\n"          // rojo y azul; verde y alfa, con cuatro de fracción
        "    .rept   %c[luces]\n"
        "    ldmia   %[f]!, {r8, r9, r10}\n"
        "    smuad   r8, r4, r8\n"
        "    smlad   r8, r5, r9, r8\n"
        "    and     r12, %[cual], r8, lsr #3\n" // de 0 a 255, por los 8 bytes de cada paso
        "    ldrd    r8, r9, [r10, r12]\n"
        "    qadd16  r6, r6, r8\n"
        "    qadd16  r7, r7, r9\n"
        "    .endr\n"
        "    usat16  r6, #12, r6\n"
        "    usat16  r7, #12, r7\n"
        "    sub     %[f], %[f], %[largo]\n"
        "    and     r6, %[altos], r6, lsl #4\n"
        "    mov     r7, r7, lsr #4\n"
        "    bic     r7, r7, %[altos]\n"
        "    orr     r6, r6, r7\n"
        "    str     r6, [%[sale]], #4\n"
        "    cmp     %[sale], %[fin]\n"
        "    bne     1b\n"
        : [normal] "+r"(normal), [sale] "+r"(sale), [f] "+r"(f)
        : [fin] "r"(fin), [cual] "r"(255 << 3), [altos] "r"(0xFF00FF00), [luces] "i"(L), [largo] "I"(8 + 12 * L)
        : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "cc", "memory");
}
void (*const kTrozo[MAX_LUCES + 1])(const u32 (*)[2], u32 *, const u32 *, const Focos *) = {trozo<0>, trozo<1>, trozo<2>, trozo<3>, trozo<4>, trozo<5>, trozo<6>, trozo<7>, trozo<8>, trozo<9>};
void pinta(const Receta &q, u32 *out) {
    const int n = q.lado; hazNormales(n);
    Focos f; int luces = 0, base[3] = {q.ambiente[0], q.ambiente[1], q.ambiente[2]};
    for (int l = 0; l < q.luces; l++) {
        const LuzHecha &z = q.luz[l]; int v[3];
        for (int k = 0; k < 3; k++) v[k] = int(-z.v[k] * (0.485f * 0.5f * 256)), base[k] += z.sombra[k];
        if (!memcmp(z.color, z.sombra, 3)) continue; // Apagada
        f.luz[luces++] = {{junta(v[1], v[0]), junta(-96, v[2])}, rampa(z)};
    }
    for (int &b : base) b = b > 2047 ? 2047 : b;
    f.base[0] = junta(base[0] * 16, base[2] * 16), f.base[1] = junta(base[1] * 16, 255 * 16);
    if (q.tipo == 1) {               // No es una esfera: el degradado, de izquierda a derecha
        const auto color = [](u32 ra, u32 v) { return (__usat16(ra, 12) << 4 & 0xFF00FF00) | (__usat16(v, 12) >> 4 & 0x00FF00FF); };
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
            u32 ra = f.base[0], v = f.base[1]; for (int l = 0; l < luces; l++) { const u32 *c = f.luz[l].rampa[x * 256 / n]; ra = __qadd16(ra, c[0]), v = __qadd16(v, c[1]); }
            out[sitioDe(x, y, n)] = color(ra, v);
        }
        return;
    }
    const int salto = q.tipo != 2 ? 0 : n > 8 ? (n / 16 * (n / 8) + n / 16) * 64 : 48; // Las de tipo 2 empiezan en el centro
    const int seguidos = n > 8 ? 64 : 16;
    for (int i = 0; i < n * n; i += seguidos) kTrozo[luces](sNormales + (i ^ salto), out + i, out + i + seguidos, &f);
}
const u32 *pintada(Esfera &e) {
    if (e.pintada == e.version) return e.puntos;
    e.pintada = e.version; pinta(e.receta, e.puntos);
    if (e.mezcla && e.otra >= 0) {
        const u32 *b = pintada(sEsferas[e.otra]); u32 cae[256]; for (int i = 0; i < 256; i++) cae[i] = (255 * (256 - e.cuanto) + i * e.cuanto) * 257;
        for (int i = 0; i < e.receta.lado * e.receta.lado; i++) {
            const u32 w = e.puntos[i], o = b[i];
            e.puntos[i] = (w >> 24) * cae[o >> 24] >> 24 << 24 | (w >> 16 & 255) * cae[o >> 16 & 255] >> 24 << 16 | (w >> 8 & 255) * cae[o >> 8 & 255] >> 24 << 8 | 255;
        }
    }
    return e.puntos;
}
Esfera *esferaDe(const char *nombre) { // Quien pregunta suele preguntar miles de veces por las mismas
    static struct { const char *nombre; unsigned paso; Esfera *e; } vistas[4]; static unsigned turno;
    for (auto &v : vistas) if (v.nombre == nombre && v.paso == swPasos) return v.e;
    const LightTextureManager *m = m3d::getLightMgr(0)->GetTextureMgr(); const LightTexture *t = m->getTextureByName(nombre); Esfera *e = nullptr;
    for (int i = 0; t && !e && i < MAX_ESFERAS && i < m->getNumLightTextures(); i++) if (m->getTexture(i) == t && sEsferas[i].receta.lado) e = &sEsferas[i];
    vistas[turno++ & 3] = {nombre, swPasos, e};
    return e;
}
} // namespace
void LightTexture::fn_804AC0E0(int i, const GXColor &, bool) {
    if (i >= MAX_ESFERAS) return;
    Receta q; memset(&q, 0, sizeof q); q.tipo = mLightType; q.lado = sTextureSize < LADO ? sTextureSize : u16(LADO);
    if (field_0x36 & 1) { const nw4r::g3d::AmbLightObj &a = mpMgr->GetAmbientObj(field_0x35); q.ambiente[0] = u8(a.r * field_0x50), q.ambiente[1] = u8(a.g * field_0x50), q.ambiente[2] = u8(a.b * field_0x50); }
    for (int k = 0; k < mpMgr->getMaxNumLightTextures() && q.luces < MAX_LUCES; k++) {
        const LightObject *o = mpMgr->GetLightObject(k); if (o == nullptr) break;
        if (!(o->CheckFlag1() && o->CheckFlag0x20() && (mpByteData1[o->GetIndex()] & 1) != 0 && (q.luces < 2 || mLightType != 1))) continue;
        LuzHecha &l = q.luz[q.luces++]; nw4r::math::VEC3 v; GXColor c; o->CalcFinalDirColor(*this, &v, &c); const GXColor s = o->GetBlack(); const f32 f = o->getField0x30();
        l.v[0] = v.x, l.v[1] = v.y, l.v[2] = v.z; l.color[0] = c.r, l.color[1] = c.g, l.color[2] = c.b;
        l.sombra[0] = u8(acota(int(s.r * f))), l.sombra[1] = u8(acota(int(s.g * f))), l.sombra[2] = u8(acota(int(s.b * f)));
        l.degradado = mpByteData2[o->GetIndex()], l.version = sVersion[l.degradado];
    }
    Esfera &e = sEsferas[i]; const bool mezcla = (field_0x36 & 2) != 0;
    if (e.de != this || e.mezcla != mezcla || memcmp(&q, &e.receta, sizeof q)) {
        e.de = this, e.mezcla = mezcla, e.receta = q, e.version = ++sVersiones;
    }
    if (!mezcla) swEsfera(dataPtr, q.lado, &e, e.version);
}
void LightTexture::draw(int i) { // Oscurecida por otra esfera
    if ((field_0x36 & 2) == 0 || i >= MAX_ESFERAS || !sEsferas[i].receta.lado) return;
    Esfera &e = sEsferas[i]; const LightTexture *otra = mpMgr->getTextureByName(mName2); const int f = int(field_0x98 * 256); int j = -1;
    for (int k = 0; otra != nullptr && j < 0 && k < MAX_ESFERAS && k < mpMgr->getNumLightTextures(); k++) if (mpMgr->getTexture(k) == otra && sEsferas[k].receta.lado == e.receta.lado) j = k;
    const u32 suya = j < 0 ? 0 : sEsferas[j].version;
    if (e.otra != j || e.cuanto != f || e.versionOtra != suya) e.otra = j, e.cuanto = f, e.versionOtra = suya, e.version = ++sVersiones;
    swEsfera(dataPtr, e.receta.lado, &e, e.version);
}
} // namespace EGG
extern "C" const u32 *swPuntos(const void *cual) { return EGG::pintada(*(EGG::Esfera *)cual); }
const u8 (*port::efecto::bola(const char *nombre, int &lado))[4] { // En filas desde arriba; vale hasta que se pida otra
    static u8 filas[EGG::LADO * EGG::LADO][4]; static const EGG::Esfera *de; static u32 version;
    EGG::Esfera *e = EGG::esferaDe(nombre); if (!e) return nullptr;
    lado = e->receta.lado;
    if (de != e || version != e->version) {
        const u32 *p = EGG::pintada(*e); de = e, version = e->version;
        for (int y = 0; y < lado; y++) for (int x = 0; x < lado; x++) { const u32 w = p[EGG::sitioDe(x, y, lado)]; u8 *c = filas[y * lado + x]; c[0] = w >> 24, c[1] = w >> 16, c[2] = w >> 8, c[3] = 255; }
    }
    return filas;
}
GXColor port::efecto::esfera(const char *nombre, const nw4r::math::VEC3 &n, float cuanto) {
    EGG::Esfera *e = EGG::esferaDe(nombre);
    if (!e) return {255, 255, 255, 255};
    const int lado = e->receta.lado;
    const float (*v)[4] = vista().m; const f32 largo = __builtin_sqrtf(n.x * n.x + n.y * n.y + n.z * n.z) + 1e-9f, medio = 0.5f * lado * cuanto / largo;
    const int x = int(lado * 0.5f + (v[0][0] * n.x + v[0][1] * n.y + v[0][2] * n.z) * medio), y = int(lado * 0.5f - (v[1][0] * n.x + v[1][1] * n.y + v[1][2] * n.z) * medio);
    const u32 w = EGG::pintada(*e)[EGG::sitioDe(x < 0 ? 0 : x >= lado ? lado - 1 : x, y < 0 ? 0 : y >= lado ? lado - 1 : y, lado)]; return {u8(w >> 24), u8(w >> 16), u8(w >> 8), 255};
}
