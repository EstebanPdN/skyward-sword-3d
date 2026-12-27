// Reads the game's GX commands (the queue of sistema/gx.cpp and the display lists of its files) and draws them with the
// port's renderer. State goes to copies of the Wii's registers; a draw turns them into a look, a surface and a mesh.
#include "cola.h"
#include "texturas.hpp"
#include "render/render.hpp"
#include "material.hpp"
#include <3ds.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <malloc.h>
#include <map>
#include <unordered_map>
#include <vector>
#include "render/cadence.hpp"
extern "C" { extern unsigned swFrecuencia; extern const bool swConRastro; extern volatile bool swSinDibujo; extern volatile unsigned swPasos; void swAspecto(const uint32_t*, unsigned); void swImagen(bool); void swFoto(const void*, unsigned, unsigned); void swPerfil(unsigned); void OSReport(const char*, ...); bool swEsJuego(bool pon, bool valor); }
extern "C" u32 __ctru_linear_heap;
struct Aparte { const bool antes = swEsJuego(true, false); ~Aparte() { swEsJuego(true, antes); } }; // Memory of ours inside a call from the game
namespace {
using namespace render;
namespace wc = ww::convert;
using Byte = std::uint8_t;
using std::uint16_t, std::uint32_t, std::uint64_t, std::int16_t;

// ---- Registers ----
uint32_t bp[256], mascara = 0xFFFFFF, konst[4][2], registro[4][2], cp[256];
union Palabra { uint32_t u; float f; };
Palabra xf[0x700]; uint32_t xr[0x60];               // Memory, and the registers from 0x1000 on
struct Paleta { const void* datos; unsigned n; } paletas[32]; const void* paletaSiguiente;
int16_t ranura[10]{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1}; // The matrix of the array A that lies in each place, or -1
struct { unsigned tipo; Byte color[4]; float a, b, cerca, lejos; } niebla;
bool sucioAspecto = true, sucioMaterial = true, sucioOjo = true;
bool enPaso; void* marca; uint32_t fondo; float anchoEfb = 640, altoEfb = 456;
struct { bool abierta; void* marca; int caja[4]; } parte; // What has been drawn in a part of the picture alone, and since when
bool gVuelca; unsigned gAlfa, gAvisos, gPasos; struct { unsigned dibujos, mallas, sueltos, sinSitio, hechas; } cuenta;
template <class... T> void avisa(const char* f, T... x) { if (gAvisos++ < 60) OSReport(f, x...); }

inline unsigned g32(const Byte* p) { uint32_t v; std::memcpy(&v, p, 4); return __builtin_bswap32(v); }
inline unsigned g16(const Byte* p) { uint16_t v; std::memcpy(&v, p, 2); return __builtin_bswap16(v); }
inline const void* direccion(uint32_t v) { v = (v & 0xFFFFFF) << 5; return reinterpret_cast<const void*>(v >= 0x10000000 && __ctru_linear_heap >= 0x30000000 ? v + 0x20000000 : v); } // As dir24 (gx.cpp): linear memory begins at 0x30000000 in a .3dsx, at 0x14000000 in the CIA
using aspectos::mezcla; using aspectos::Huella;

// ---- Vertices ----
struct Parte { Byte clase, n, tipo, fr, bytes; };    // clase: 0 none, 1 in place, 2 and 3 an index of one or two bytes
struct Formato { uint32_t vcd0 = ~0u, vcd1 = 0, vat[3]{}; Byte indices = 0, tam = 0; Parte p[12]; uint16_t sitio[12]; bool pn = false; Byte texIdx = 0; }; // position, normal, colours, coordinates
constexpr Byte kTam[8]{1, 1, 2, 2, 4, 4, 4, 4}, kColor[8]{2, 3, 4, 2, 3, 4, 4, 4};
const Formato& formato(unsigned f) {
    static Formato f_[8]; Formato& x = f_[f];
    const uint32_t v0 = cp[0x50], v1 = cp[0x60], a = cp[0x70 + f], b = cp[0x80 + f], c = cp[0x90 + f];
    if (x.vcd0 == v0 && x.vcd1 == v1 && x.vat[0] == a && x.vat[1] == b && x.vat[2] == c) return x;
    x.vcd0 = v0, x.vcd1 = v1, x.vat[0] = a, x.vat[1] = b, x.vat[2] = c;
    const auto pon = [&](unsigned i, uint32_t clase, unsigned n, unsigned tipo, unsigned fr) { x.p[i] = {Byte(clase & 3), Byte(n), Byte(tipo & 7), Byte(fr & 31), Byte(n * kTam[tipo & 7])}; };
    pon(0, v0 >> 9, 2 + (a & 1), a >> 1, a >> 4);
    pon(1, v0 >> 11, a >> 9 & 1 ? 9 : 3, a >> 10, 0);
    if (a >> 31 && x.p[1].clase > 1) x.p[1].bytes = 0; // Three indices: counted below
    for (unsigned k = 0; k < 2; ++k) { pon(2 + k, v0 >> (13 + 2 * k), 1, a >> (14 + 4 * k), 0); x.p[2 + k].bytes = kColor[a >> (14 + 4 * k) & 7]; }
    const uint32_t t[8][2]{{a >> 21, a >> 25}, {b, b >> 4}, {b >> 9, b >> 13}, {b >> 18, b >> 22}, {b >> 27, c}, {c >> 5, c >> 9}, {c >> 14, c >> 18}, {c >> 23, c >> 27}};
    for (unsigned k = 0; k < 8; ++k) pon(4 + k, v1 >> 2 * k, 1 + (t[k][0] & 1), t[k][0] >> 1, t[k][1]);
    unsigned s = 0; x.pn = v0 & 1; x.texIdx = 0;
    for (unsigned k = 0; k < 9; ++k) s += v0 >> k & 1;
    x.indices = Byte(s);
    for (unsigned i = 0; i < 12; ++i) { x.sitio[i] = uint16_t(s); s += x.p[i].clase == 1 ? x.p[i].bytes : x.p[i].clase == 0 ? 0 : (x.p[i].clase - 1) * (i == 1 && a >> 31 && a >> 9 & 1 ? 3 : 1); }
    x.tam = Byte(s);
    return x;
}
inline const Byte* donde(const Formato& f, unsigned i, const Byte* v, bool& grande) {
    const Parte& p = f.p[i]; v += f.sitio[i];
    if (p.clase == 1) { grande = true; return v; }
    grande = false; return reinterpret_cast<const Byte*>(cp[0xA0 + i]) + (p.clase == 2 ? *v : g16(v)) * cp[0xB0 + i];
}
inline float numero(const Byte* p, unsigned tipo, float escala, unsigned k, bool grande) {
    switch (tipo) {
    case 0: return p[k] * escala;
    case 1: return std::int8_t(p[k]) * escala;
    case 2: case 3: { uint16_t v; std::memcpy(&v, p + 2 * k, 2); if (grande) v = __builtin_bswap16(v); return (tipo == 2 ? float(v) : float(int16_t(v))) * escala; }
    default: { uint32_t v; std::memcpy(&v, p + 4 * k, 4); if (grande) v = __builtin_bswap32(v); return std::bit_cast<float>(v); }
    }
}
inline float escalaDe(const Parte& p) { return p.tipo >= 4 ? 1.f : 1.f / float(1u << p.fr); }
inline float escalaNormal(const Parte& p) { return p.tipo >= 4 ? 1.f : p.tipo < 2 ? 1.f / 64 : 1.f / 16384; }
inline void colorDe(const Byte* p, unsigned tipo, bool grande, Byte* c) {
    const auto corto = [&] { return grande ? g16(p) : unsigned(p[0] | p[1] << 8); };
    switch (tipo) {
    case 0: { const unsigned v = corto(), r = v >> 11, g = v >> 5 & 63, b = v & 31; c[0] = Byte(r << 3 | r >> 2), c[1] = Byte(g << 2 | g >> 4), c[2] = Byte(b << 3 | b >> 2), c[3] = 255; break; }
    case 1: case 2: c[0] = p[0], c[1] = p[1], c[2] = p[2], c[3] = 255; break;
    case 3: { const unsigned v = corto(); c[0] = Byte((v >> 12) * 17), c[1] = Byte((v >> 8 & 15) * 17), c[2] = Byte((v >> 4 & 15) * 17), c[3] = Byte((v & 15) * 17); break; }
    case 4: { const unsigned v = unsigned(p[0]) << 16 | unsigned(p[1]) << 8 | p[2]; for (unsigned k = 0; k < 4; ++k) { const unsigned x = v >> (18 - 6 * k) & 63; c[k] = Byte(x << 2 | x >> 4); } break; }
    default: std::memcpy(c, p, 4);
    }
}

// ---- Looks: the colour stages as the PICA's combiners (material.hpp) ----
using aspectos::Aspecto;
std::unordered_map<uint64_t, Aspecto*> gAspectos;
inline int16_t once(uint32_t x) { return int16_t(std::int32_t(x << 21) >> 21); }
inline unsigned etapas() { return (bp[0] >> 10 & 15) + 1; }
void traeAspectos() { // Those prepared on the Mac
    FILE* f = fopen("sdmc:/3ds/skyward/aspectos.bin", "rb"); if (!f) return;
    uint32_t c[4]; if (fread(c, 4, 4, f) == 4 && c[0] == aspectos::kMagia && c[1] == sizeof(aspectos::Entrada)) {
        auto* e = new aspectos::Entrada[c[2]]; if (fread(e, sizeof *e, c[2], f) == c[2]) for (unsigned i = 0; i < c[2]; ++i) gAspectos[e[i].clave] = &e[i].a;
        OSReport("%u aspectos preparados\n", unsigned(gAspectos.size()));
    }
    fclose(f);
}
// A look nobody prepared (aspectos.sh) can take minutes to make here. A thread of the lowest priority does it, and until
// then what wears it is not drawn: the game goes on.
struct Encargo { aspectos::Registros r; Aspecto* a; }; std::vector<Encargo> gEncargos; LightLock gCerrojoEncargos = 1; LightEvent gHayEncargo;
void prepara(void*) {
    for (;;) {
        Encargo e{}; LightLock_Lock(&gCerrojoEncargos); if (!gEncargos.empty()) e = gEncargos.front(), gEncargos.erase(gEncargos.begin()); LightLock_Unlock(&gCerrojoEncargos);
        if (!e.a) { LightEvent_Wait(&gHayEncargo); continue; }
        const u64 t0 = svcGetSystemTick(); std::string aviso; Aspecto n = aspectos::compila(e.r, aviso); const bool vale = n.vale;
        n.vale = false; *e.a = n; __sync_synchronize(); e.a->vale = vale; // Whole before anybody uses it
        avisa("aspecto nuevo: %u etapas en %u ms, %u hechas: %s\n", aspectos::etapas(e.r), unsigned((svcGetSystemTick() - t0) / 268112), unsigned(n.look.stageCount), aviso.c_str());
    }
}
void encarga(const aspectos::Registros& r, Aspecto* a) {
    static const bool puesto = [] { LightEvent_Init(&gHayEncargo, RESET_ONESHOT); Thread t = threadCreate(prepara, nullptr, 256 * 1024, 0x3D, 2, true); return (t ? t : threadCreate(prepara, nullptr, 256 * 1024, 0x3D, -2, true)) != nullptr; }();
    if (!puesto) return;
    LightLock_Lock(&gCerrojoEncargos); gEncargos.push_back({r, a}); LightLock_Unlock(&gCerrojoEncargos); LightEvent_Signal(&gHayEncargo);
}
const Aspecto* aspecto() {
    static const Aspecto* ultimo; if (!sucioAspecto) return ultimo;
    static bool traidos; if (!traidos) traidos = true, traeAspectos();
    sucioAspecto = false;
    aspectos::Registros r; r.modo = bp[0], r.alfa = bp[0xF3], r.mezcla = bp[0x41], r.z = bp[0x40], r.niebla = niebla.tipo & 7;
    std::memcpy(r.etapa, bp + 0xC0, sizeof r.etapa); std::memcpy(r.orden, bp + 0x28, sizeof r.orden); std::memcpy(r.konst, bp + 0xF6, sizeof r.konst); std::memcpy(r.coord, xr + 0x40, sizeof r.coord); std::memcpy(r.canal, xr + 0x0E, sizeof r.canal);
    Aspecto*& a = gAspectos[aspectos::clave(r)];
    if (!a) {
        swAspecto(reinterpret_cast<const uint32_t*>(&r), aspectos::kPalabras); a = new Aspecto{}; encarga(r, a);
    }
    return ultimo = a;
}

// ---- Surfaces: the look with the images, matrices and colours of the moment ----
uint32_t pruebaAlfa(uint32_t v) {
    static std::map<uint32_t, uint32_t> hechas; const auto [i, nueva] = hechas.emplace(v, 0); if (!nueva) return i->second;
    using native::Compare; static constexpr Compare kC[8]{Compare::Never, Compare::Less, Compare::Equal, Compare::LessEqual, Compare::Greater, Compare::NotEqual, Compare::GreaterEqual, Compare::Always};
    const auto pasa = [](unsigned c, int a, int r) { return (c & 1 && a < r) || (c & 2 && a == r) || (c & 4 && a > r); };
    const unsigned c0 = v >> 16 & 7, c1 = v >> 19 & 7, op = v >> 22 & 3; const int r0 = v & 255, r1 = v >> 8 & 255; bool quiere[256]; unsigned cuantos = 0;
    for (int a = 0; a < 256; ++a) { const bool x = pasa(c0, a, r0), y = pasa(c1, a, r1); cuantos += quiere[a] = op == 0 ? x && y : op == 1 ? x || y : op == 2 ? x != y : x == y; }
    if (cuantos == 256) return i->second = native::alphaWord(Compare::Always, 0);
    if (!cuantos) return i->second = native::alphaWord(Compare::Never, 0);
    unsigned menos = 257;
    for (const auto& [c, r] : {std::pair{c0, r0}, std::pair{c1, r1}}) { unsigned mal = 0; for (int a = 0; a < 256; ++a) mal += pasa(c, a, r) != quiere[a]; if (mal < menos) menos = mal, i->second = native::alphaWord(kC[c], unsigned(r)); }
    return i->second;
}
native::PixelState pixeles() {
    using native::Factor; using native::Compare;
    static constexpr Factor kDe[8]{Factor::Zero, Factor::One, Factor::Destination, Factor::OneMinusDestination, Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha};
    static constexpr Factor kA[8]{Factor::Zero, Factor::One, Factor::Source, Factor::OneMinusSource, Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha};
    static constexpr Compare kZ[8]{Compare::Never, Compare::Greater, Compare::Equal, Compare::GreaterEqual, Compare::Less, Compare::NotEqual, Compare::LessEqual, Compare::Always};
    native::PixelState s; const uint32_t b = bp[0x41], z = bp[0x40];
    s.alphaTest = pruebaAlfa(bp[0xF3]); s.operation = native::kBlending; s.logic = 0;
    s.blend = b >> 11 & 1 ? (native::blendWord(Factor::One, Factor::One) | 2u | 2u << 8) : b & 1 ? native::blendWord(kDe[b >> 8 & 7], kA[b >> 5 & 7]) : b >> 4 & 1 ? native::kNoBlend : native::kCover;
    // The picture's alpha says what shines (eggDrawPathBloom.cpp): what is opaque writes its own or, without leave to, 0
    const uint32_t color = b >> 3 & 1 ? native::kWriteColor | (s.blend == native::kNoBlend || s.blend == native::kCover ? native::kWriteAlpha : 0) : 0;
    s.depth = z & 1 ? native::depthWord(kZ[z >> 1 & 7], color | (z >> 4 & 1 ? native::kWriteDepth : 0)) : color;
    s.cull = bp[0] >> 14 & 3;
    return s;
}
constexpr Byte kUnidad[8]{0, 1, 2, 3, 0x20, 0x21, 0x22, 0x23};
struct Copiada { std::uintptr_t donde; unsigned paso; }; std::vector<Copiada> gCopiadas;
void apunta(const void*);
struct { bool hay; native::Image i; } nativas[8];    // Converted images that a texture unit holds; data is the whole address
const native::Image* imagen(unsigned mapa) {
    if (nativas[mapa & 7].hay) { auto* im = keep<native::Image>(); if (!im) return nullptr; *im = nativas[mapa & 7].i; im->data -= std::int32_t(reinterpret_cast<std::uintptr_t>(im)); return im; }
    const unsigned u = kUnidad[mapa & 7]; const uint32_t f = bp[0x8C + u], m0 = bp[0x80 + u], m1 = bp[0x84 + u], tl = bp[0x98 + u]; const void* d = direccion(bp[0x94 + u]);
    for (const Copiada& c : gCopiadas) if (c.donde == std::uintptr_t(d)) return nullptr;
    const unsigned maxLod = m1 >> 8 & 255;
    const native::Image* base = sw::textura({d, bp[0x88 + u] & 0xFFFFF, Byte(f), Byte(tl >> 10 & 3), Byte(f >> 8 & 1 ? 1 + (maxLod + 15) / 16 : 1), paletas[tl & 31].datos, uint16_t(paletas[tl & 31].n)});
    if (!base) { avisa("textura %p formato %u sin hacer\n", d, unsigned(f & 255)); return nullptr; }
    apunta(d); auto* im = keep<native::Image>(); if (!im) return base;
    *im = *base; im->data += std::int32_t(reinterpret_cast<const Byte*>(base) - reinterpret_cast<const Byte*>(im));
    im->wrapS = m0 & 3, im->wrapT = m0 >> 2 & 3, im->magFilter = m0 >> 4 & 1;
    static constexpr Byte kFiltro[8]{0, 1, 2, 3, 4, 5, 0, 1}; const unsigned mi = m0 >> 5 & 7; im->minFilter = kFiltro[mi];
    if (mi < 2) im->levels = 1; else im->levelBias = int16_t(std::int8_t(m0 >> 9 & 255) * 100 / 32);
    return im;
}
void matrizDe(unsigned c, bool abc, Matrix& r) { // Of coordinate c: its matrix, then the second one
    const unsigned id = c < 4 ? cp[0x30] >> (6 + 6 * c) & 63 : cp[0x40] >> 6 * (c - 4) & 63; const bool tres = xr[0x40 + c] >> 1 & 1;
    float m[3][4]; for (unsigned i = 0; i < 12; ++i) (&m[0][0])[i] = xf[id * 4 + i].f;
    if (!tres) m[2][0] = m[2][1] = m[2][2] = 0, m[2][3] = 1;
    const unsigned dual = xr[0x50 + c] & 63; if (!abc) for (auto& f : m) f[3] += f[2], f[2] = 0; // The vertex's third number is 1
    if (dual == 61) { std::memcpy(&r, m, sizeof m); return; }
    const Palabra* p = &xf[0x500 + dual * 4];
    for (unsigned i = 0; i < 3; ++i) for (unsigned k = 0; k < 4; ++k) r.m[i][k] = p[i * 4].f * m[0][k] + p[i * 4 + 1].f * m[1][k] + p[i * 4 + 2].f * m[2][k] + (k == 3 ? p[i * 4 + 3].f : 0);
}
const Surface* superficie(const Aspecto*& a) {
    static const Surface* ultima; static const Aspecto* suyo; static unsigned paso = ~0u;
    a = aspecto(); if (!a->vale) return nullptr;
    if (!sucioMaterial && ultima && suyo == a && paso == render::step()) return ultima;
    Surface s; std::memset(&s, 0, sizeof s); s.look = &a->look; Byte crudas = 0;
    for (unsigned u = 0; u < 3; ++u) {
        const unsigned mapa = a->look.unit[u]; if (mapa == native::U_None || mapa == native::U_FogRamp) continue;
        s.image[u] = imagen(mapa);
        const native::LookCoordinate& c = a->look.coordinate[u]; if (c.generator == native::Generator::Light) continue;
        const bool abc = c.generator == native::Generator::Position || c.generator == native::Generator::Normal;
        if (auto* m = keep<Matrix>()) { matrizDe(c.matrix & 7, abc, *m); s.texture[u] = m; }
        if (abc) crudas |= 1u << u;
    }
    s.reserved = crudas;
    for (unsigned k = 0; k < 3; ++k) { const auto& q = registro[k + 1]; s.colors.color[k][0] = once(q[0]), s.colors.color[k][1] = once(q[1] >> 12), s.colors.color[k][2] = once(q[1]), s.colors.color[k][3] = once(q[0] >> 12); }
    for (unsigned k = 0; k < 4; ++k) { const auto& q = konst[k]; s.colors.konst[k][0] = Byte(q[0]), s.colors.konst[k][1] = Byte(q[1] >> 12), s.colors.konst[k][2] = Byte(q[1]), s.colors.konst[k][3] = Byte(q[0] >> 12); }
    const uint32_t am = xr[0x0A + a->canal], ma = xr[0x0C + a->canal]; for (unsigned k = 0; k < 4; ++k) s.colors.ambient[k] = Byte(am >> (24 - 8 * k)), s.colors.material[k] = Byte(ma >> (24 - 8 * k)), s.colors.fog[k] = niebla.color[k];
    s.pixel = pixeles();
    if (niebla.tipo & 7) s.fogStart = niebla.a, s.fogEnd = niebla.b;
    // The lights that reach this shape most: the renderer has room for two
    struct { unsigned l; float fuerza, cae; } dos[2]{}; unsigned luces = 0;
    uint32_t piden[2]; for (unsigned q = 0; q < 2; ++q) { const uint32_t k = xr[0x0E + a->canal + 2 * q]; piden[q] = k >> 1 & 1 ? (k >> 2 & 15) | (k >> 11 & 15) << 4 : 0; }
    for (unsigned l = 0; l < 8; ++l) if ((piden[0] | piden[1]) >> l & 1) {
        const Palabra* x = &xf[0x600 + 16 * l]; const uint32_t c = x[3].u; if (!(c >> 8)) continue;
        const float d[3]{x[10].f - xf[3].f, x[11].f - xf[7].f, x[12].f - xf[11].f}, d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        float cae = 0;
        if (xr[0x0E + a->canal] >> 9 & 1 && (x[8].f > 0 || x[9].f > 0)) { // 1 / (k0 + k1 d + k2 d d), as a fall with the square that halves at the same distance
            const float k0 = std::max(x[7].f, 1e-6f), k1 = x[8].f, k2 = x[9].f, mitad = k2 > 0 ? (std::sqrt(k1 * k1 + 4 * k2 * k0) - k1) / (2 * k2) : k0 / k1;
            cae = 1 / (mitad * mitad);
        }
        const float fuerza = float(std::max({c >> 24, c >> 16 & 255, c >> 8 & 255})) / (1 + cae * d2); if (fuerza < 1) continue;
        unsigned n = luces < 2 ? luces++ : dos[0].fuerza < dos[1].fuerza ? 0 : 1; if (dos[n].fuerza < fuerza) dos[n] = {l, fuerza, cae};
    }
    for (unsigned q = 0; q < 2; ++q) {
        const uint32_t k = xr[0x0E + a->canal + 2 * q]; s.channel[q] = uint16_t((k >> 1 & 1) | (k & 1) << 1 | (k >> 6 & 1) << 2);
        for (unsigned n = 0; n < luces; ++n) if (piden[q] >> dos[n].l & 1) s.channel[q] |= native::ChannelLight0 << n;
    }
    for (unsigned n = 0; n < luces; ++n) if (auto* l = keep<Light>()) {
        const Palabra* x = &xf[0x600 + 16 * dos[n].l]; for (unsigned k = 0; k < 4; ++k) l->color[k] = float(x[3].u >> (24 - 8 * k) & 255) / 255; for (unsigned k = 0; k < 3; ++k) l->place[k] = x[10 + k].f;
        l->fall = dos[n].cae; s.light[n] = l;
    }
    sucioMaterial = false; suyo = a; paso = render::step();
    return ultima = keepSurface(s);
}

// ---- Steps and the eye ----
void abrePaso() {
    if (enPaso) return;
    beginStep(swSinDibujo ? 0 : picturesForStep(swFrecuencia)); clearColor(fondo); enPaso = true; parte.abierta = false; marca = render::mark(); sucioOjo = sucioMaterial = true; sw::pasoTexturas(render::step());
    std::erase_if(gCopiadas, [](const Copiada& c) { return render::step() - c.paso > 60; });
}
float xf_f(unsigned r) { return std::bit_cast<float>(xr[r]); }
bool ojo() { // False: nothing would be seen
    static bool ve = true; abrePaso(); if (!sucioOjo) return ve;
    sucioOjo = false;
    Palabra v[6], p[7]; for (unsigned i = 0; i < 6; ++i) v[i].u = xr[0x1A + i]; for (unsigned i = 0; i < 7; ++i) p[i].u = xr[0x20 + i];
    const float ex = float((bp[0x59] & 0x3FF) * 2), ey = float((bp[0x59] >> 10 & 0x3FF) * 2), sx = float(400) / anchoEfb, sy = 240.f / altoEfb;
    const float w = 2 * v[0].f * sx, h = -2 * v[1].f * sy, x = (v[3].f - ex - v[0].f) * sx, y = (v[4].f - ey + v[1].f) * sy;
    float m[4][4]{};
    if (p[6].u) { m[0][0] = p[0].f, m[0][3] = p[1].f, m[1][1] = p[2].f, m[1][3] = p[3].f, m[2][2] = p[4].f, m[2][3] = p[5].f, m[3][3] = 1; }
    else { m[0][0] = p[0].f, m[0][2] = p[1].f, m[1][1] = p[2].f, m[1][2] = p[3].f, m[2][2] = p[4].f, m[2][3] = p[5].f, m[3][2] = -1; }
    const float lejos = v[5].f / 16777215.f, rango = v[2].f / 16777215.f; // Depths of the far plane, and between the two
    if (lejos != 1 || rango != 1) for (unsigned k = 0; k < 4; ++k) m[2][k] = m[2][k] * rango + m[3][k] * (lejos - 1);
    // The PICA draws only inside its picture: a part of the viewport, and the projection of that part.
    const float x0 = std::max(0.f, x), y0 = std::max(0.f, y), x1 = std::min(400.f, x + w), y1 = std::min(240.f, y + h);
    if (!(x1 - x0 >= 1 && y1 - y0 >= 1)) return ve = false;
    if (x0 != x || y0 != y || x1 != x + w || y1 != y + h) {
        const float a = w / (x1 - x0), b = ((x + w / 2) - (x0 + x1) / 2) / ((x1 - x0) / 2), c = h / (y1 - y0), d = -((y + h / 2) - (y0 + y1) / 2) / ((y1 - y0) / 2);
        for (unsigned k = 0; k < 4; ++k) m[0][k] = m[0][k] * a + m[3][k] * b, m[1][k] = m[1][k] * c + m[3][k] * d;
    }
    const int tx = int(bp[0x20] >> 12 & 0x7FF) - int(ex), ty = int(bp[0x20] & 0x7FF) - int(ey), tx1 = int(bp[0x21] >> 12 & 0x7FF) - int(ex) + 1, ty1 = int(bp[0x21] & 0x7FF) - int(ey) + 1;
    const int cx = int(std::floor(float(tx) * sx)), cy = int(std::floor(float(ty) * sy)), cx1 = int(std::ceil(float(tx1) * sx)), cy1 = int(std::ceil(float(ty1) * sy));
    if (cx1 <= 0 || cy1 <= 0 || cx >= 400 || cy >= 240 || cx1 <= cx || cy1 <= cy) return ve = false;
    // A pass that only draws in a part of the picture may be there to be copied and emptied: copia() takes it back from here.
    const int px = int(v[3].f - ex - v[0].f), py = int(v[4].f - ey + v[1].f); const int caja[4]{std::max(tx, px), std::max(ty, py), std::min(tx1, px + int(2 * v[0].f)), std::min(ty1, py - int(2 * v[1].f))};
    if (caja[2] - caja[0] >= 600 && caja[3] - caja[1] >= 440) parte.abierta = false;
    else if (!parte.abierta) { parte.abierta = true, parte.marca = render::mark(); std::memcpy(parte.caja, caja, sizeof caja); }
    else for (unsigned k = 0; k < 4; ++k) parte.caja[k] = k < 2 ? std::min(parte.caja[k], caja[k]) : std::max(parte.caja[k], caja[k]);
    viewport(x0, y0, x1 - x0, y1 - y0); scissor(cx, cy, cx1 - cx, cy1 - cy); flat(m);
    return ve = true;
}
inline Matrix matrizXf(unsigned fila) { Matrix m; std::memcpy(&m, &xf[fila * 4], sizeof m); return m; }

void vuelca(const char* que, unsigned op, unsigned n, const Aspecto* a, const Surface* s) {
    OSReport("%s %02x %u asp%d v%d,%d %dx%d t %x %x pe%x z%x a%x k%02x%02x%02x%02x\n", que, op, n, s ? int(a->vale) : -1, int(xf_f(0x1D) - 342), int(xf_f(0x1E) - 342), int(2 * xf_f(0x1A)), int(-2 * xf_f(0x1B)), s && s->image[0] ? unsigned(bp[0x94]) : 0, s && s->image[1] ? unsigned(bp[0x95]) : 0, bp[0x41], bp[0x40], bp[0xF3], s ? s->colors.konst[0][0] : 0, s ? s->colors.konst[0][1] : 0, s ? s->colors.konst[0][2] : 0, s ? s->colors.konst[0][3] : 0);
}

// ---- Vertices written by the game's code ----
void sueltos(unsigned op, const Formato& f, unsigned n, const Byte* d) {
    if (!n) return;
    ++cuenta.sueltos; const unsigned clase = op & 0xF8; if (clase == 0xB8 || (bp[0] >> 14 & 3) == 3) return;
    if (!ojo()) return;
    const Aspecto* a; const Surface* s = superficie(a); if (gVuelca) vuelca("S", op, n, a, s); if (!s) return;
    const bool linea = clase == 0xA8 || clase == 0xB0, hayColor = f.p[2 + a->canal].clase != 0, necesita = s->channel[0] & 1 || s->reserved;
    const Matrix fija = matrizXf(cp[0x30] & 63); const bool aqui = !necesita && (n <= 128 || f.pn || linea);
    uint16_t flags = native::ShapeColor; unsigned stride = 16; bool t[2];
    for (unsigned k = 0; k < 2; ++k) { t[k] = a->fuente[k] < 8 && f.p[4 + a->fuente[k]].clase; if (t[k]) flags |= k ? native::ShapeTexture1 | native::ShapeTexture1Float : native::ShapeTexture0 | native::ShapeTexture0Float, stride += 8; }
    const bool normal = necesita; if (normal) flags |= native::ShapeNormal, stride += 8;
    const Pose* pose = eye();
    if (!aqui) { auto* p = keep<Pose>(); auto* m = keep<Matrix>(); if (!p || !m) return; *m = f.pn ? matrizXf(d[0] & 63) : fija; *p = {m, nullptr, nullptr, 1, true, false, 0, 0}; pose = p; }
    Primitive tipo = clase == 0x80 || clase == 0x88 ? Primitive::Quads : clase == 0x90 ? Primitive::Triangles : clase == 0x98 ? Primitive::Strip : Primitive::Fan;
    unsigned salen = n; if (tipo == Primitive::Quads) salen = n & ~3u; else if (linea) salen = (clase == 0xA8 ? n / 2 : n - 1) * 4, tipo = Primitive::Quads;
    if (!salen) return;
    static std::vector<Byte> junta; Byte* out;
    if (linea) { junta.resize(n * stride); out = junta.data(); }
    else if (tipo == Primitive::Quads && salen <= 4 * kMostQuads) out = static_cast<Byte*>(quads(s, pose, flags, stride, salen / 4));
    else { out = static_cast<Byte*>(vertexBytes(salen * stride)); if (!out) { ++cuenta.sinSitio; return; } batch(s, pose, tipo, flags, stride, out, salen); }
    const float ep = escalaDe(f.p[0]), en = escalaNormal(f.p[1]); Byte* w = out;
    for (unsigned i = 0; i < (linea ? n : salen); ++i, d += f.tam) {
        bool g; const Byte* p = donde(f, 0, d, g); float v[3]; for (unsigned k = 0; k < 3; ++k) v[k] = k < f.p[0].n ? numero(p, f.p[0].tipo, ep, k, g) : 0;
        if (aqui) { const Matrix otra = f.pn ? matrizXf(d[0] & 63) : Matrix{}; const Matrix& m = f.pn ? otra : fija; float q[3]; for (unsigned r = 0; r < 3; ++r) q[r] = m.m[r][0] * v[0] + m.m[r][1] * v[1] + m.m[r][2] * v[2] + m.m[r][3]; std::memcpy(v, q, 12); }
        std::memcpy(w, v, 12); w += 12;
        if (normal) { int16_t q[4]{0, 0, 16384, 0}; if (f.p[1].clase) { p = donde(f, 1, d, g); for (unsigned k = 0; k < 3; ++k) q[k] = int16_t(std::clamp(numero(p, f.p[1].tipo, en, k, g), -1.9f, 1.9f) * 16384); } std::memcpy(w, q, 8); w += 8; }
        for (unsigned k = 0; k < 2; ++k) if (t[k]) { const unsigned c = 4 + a->fuente[k]; p = donde(f, c, d, g); const float e = escalaDe(f.p[c]); float q[2]{numero(p, f.p[c].tipo, e, 0, g), f.p[c].n > 1 ? numero(p, f.p[c].tipo, e, 1, g) : 0}; std::memcpy(w, q, 8); w += 8; }
        if (hayColor) { p = donde(f, 2 + a->canal, d, g); colorDe(p, f.p[2 + a->canal].tipo, g, w); } else std::memset(w, 255, 4);
        w += 4;
    }
    if (!linea) gAlfa = std::max<unsigned>(gAlfa, out[stride - 1]);
    if (gVuelca && salen >= 3) { // Two opposite corners as they reach the renderer, the projection, and the colours of the material
        const auto g = [&](unsigned i, unsigned k) { float v; std::memcpy(&v, out + i * stride + 4 * k, 4); return double(v); }; const Byte* c = out + stride - 4;
        OSReport("  (%.1f %.1f %.1f)-(%.1f %.1f %.1f) st %.2f %.2f-%.2f %.2f c%02x%02x%02x%02x P%d %.4f %.2f %.4f %.2f %.4f %.2f fl%x r %06x%06x %06x%06x %06x%06x k1 %06x%06x n%u\n", g(0, 0), g(0, 1), g(0, 2), g(2, 0), g(2, 1), g(2, 2), g(0, normal ? 5 : 3), g(0, normal ? 6 : 4), g(2, normal ? 5 : 3), g(2, normal ? 6 : 4), c[0], c[1], c[2], c[3],
                 int(xr[0x26]), double(xf_f(0x20)), double(xf_f(0x21)), double(xf_f(0x22)), double(xf_f(0x23)), double(xf_f(0x24)), double(xf_f(0x25)), flags, registro[1][0], registro[1][1], registro[2][0], registro[2][1], registro[3][0], registro[3][1], konst[1][0], konst[1][1], bp[0] >> 10 & 15);
    }
    if (!linea) return;
    // A line is a thin quad on the screen's plane, one pixel wide; only drawings on that plane have lines.
    auto* q = static_cast<Byte*>(vertexBytes(salen * stride)); if (!q) return;
    batch(s, pose, Primitive::Quads, flags, stride, q, salen);
    const float ancho = std::max(1.f, float(bp[0x22] & 255) / 6) * 0.5f;
    for (unsigned i = 0; i < salen / 4; ++i) {
        const Byte *u = &junta[(clase == 0xA8 ? 2 * i : i) * stride], *v = u + stride; float A[2], B[2]; std::memcpy(A, u, 8); std::memcpy(B, v, 8);
        float dx = B[0] - A[0], dy = B[1] - A[1]; const float l = std::sqrt(dx * dx + dy * dy), e = l > 0 ? ancho / l : 0; dx *= e, dy *= e;
        for (unsigned k = 0; k < 4; ++k, q += stride) { std::memcpy(q, k == 0 || k == 3 ? u : v, stride); float c[2]; std::memcpy(c, q, 8); const float sg = k < 2 ? 1.f : -1.f; c[0] -= dy * sg, c[1] += dx * sg; std::memcpy(q, c, 8); }
    }
}

// ---- Meshes: a run of draws in a display list, made once ----
uint32_t gPaginas[0x40000000 >> 17]; // A bit for each 4 KB something was made from: most memory given back has none
void apunta(const void* p) { const auto a = std::uintptr_t(p) >> 12; gPaginas[a >> 5 & 0x1FFF] |= 1u << (a & 31); }
struct Malla { native::Model* modelo; const Byte* fin; uint32_t bytes, usada, mirada, muestra; const void* puntos; uint32_t tamPuntos; uint16_t matrices; bool piel; int16_t mapa[10]; uint16_t deFuera; int16_t antes[10]; };
std::unordered_map<uint64_t, Malla> gMallas; unsigned gBytesMallas;
uint32_t muestra(const void* p, uint32_t n) { const auto* w = static_cast<const uint32_t*>(p); n /= 4; const uint32_t paso = std::max<uint32_t>(1, n / 24); uint32_t h = n; for (uint32_t i = 0; i < n; i += paso) h = mezcla(h, w[i]); return h; }
inline bool esDibujo(unsigned op) { return op >= 0x80 && op < 0xC0; }

bool hazMalla(Malla& M, const Formato& f, const Aspecto& a, const Byte* p, const Byte* fin, bool normales) {
    static std::vector<Byte> vs; static std::vector<uint16_t> is, tabla, deGrupo; static std::vector<uint32_t> hash, de; static std::vector<native::Group> grupos; static std::vector<Byte> claves;
    vs.clear(); is.clear(); tabla.clear(); grupos.clear(); claves.clear(); de.clear(); deGrupo.clear();
    const bool piel = f.pn; const unsigned canal = 2 + a.canal; bool t[2], fl[2]; float paso[2]{1, 1};
    uint16_t flags = 0; unsigned stride = 12;
    if (piel) flags |= native::ShapeSkin; if (normales && f.p[1].clase) flags |= native::ShapeNormal; const bool corta = flags; if (corta) stride += 8;
    for (unsigned k = 0; k < 2; ++k) {
        const Parte* q = a.fuente[k] < 8 ? &f.p[4 + a.fuente[k]] : nullptr; t[k] = q && q->clase; fl[k] = t[k] && (q->tipo >= 4 || q->tipo == 2); if (!t[k]) continue;
        flags |= (k ? native::ShapeTexture1 : native::ShapeTexture0) | (fl[k] ? (k ? native::ShapeTexture1Float : native::ShapeTexture0Float) : 0); stride += fl[k] ? 8 : 4; if (!fl[k]) paso[k] = escalaDe(*q);
    }
    if (f.p[canal].clase) flags |= native::ShapeColor, stride += 4;
    const float ep = escalaDe(f.p[0]), en = escalaNormal(f.p[1]);
    int numeroDe[10]; std::fill(numeroDe, numeroDe + 10, -1); int16_t mapa[10]; std::memcpy(mapa, ranura, sizeof mapa);
    std::size_t desde = 0; unsigned primera = 0; int maximo = 0; float lo[3]{1e30f, 1e30f, 1e30f}, hi[3]{-1e30f, -1e30f, -1e30f}; unsigned tamHash = 1024; hash.assign(tamHash, 0);
    const auto cierraGrupo = [&] {
        if (is.size() > desde) grupos.push_back({uint32_t(desde), uint32_t(is.size() - desde), uint16_t(primera), uint16_t(tabla.size() - primera)});
        desde = is.size(); primera = unsigned(tabla.size()); std::fill(numeroDe, numeroDe + 10, -1);
    };
    uint16_t cargadas = 0; M.deFuera = 0; std::memcpy(M.antes, ranura, sizeof M.antes);
    const auto vertice = [&](const Byte* d) -> uint32_t {
        unsigned num = 0;
        if (piel) { const unsigned r = std::min(9u, d[0] / 3u); if (!(cargadas >> r & 1)) M.deFuera |= 1u << r; if (numeroDe[r] < 0) { const uint16_t m = uint16_t(std::max<int>(0, mapa[r])); unsigned k = primera; while (k < tabla.size() && tabla[k] != m) ++k; if (k == tabla.size()) tabla.push_back(m), maximo = std::max(maximo, int(m)); numeroDe[r] = int(k - primera); } num = unsigned(numeroDe[r]); }
        uint32_t h = mezcla(unsigned(grupos.size()) * 32 + num, f.tam); for (unsigned i = f.pn; i < f.tam; ++i) h = (h ^ d[i]) * 16777619u; h ^= h >> 15;
        for (uint32_t i = h & (tamHash - 1);; i = (i + 1) & (tamHash - 1)) {
            const uint32_t v = hash[i]; if (!v) { hash[i] = uint32_t(de.size()) + 1; break; }
            const Byte* o = &claves[(v - 1) * f.tam]; if (deGrupo[v - 1] == uint16_t(grupos.size() * 20 + num) && !std::memcmp(o + f.pn, d + f.pn, f.tam - f.pn)) return v - 1;
        }
        const uint32_t yo = uint32_t(de.size()); de.push_back(h); deGrupo.push_back(uint16_t(grupos.size() * 20 + num)); claves.insert(claves.end(), d, d + f.tam);
        if (de.size() * 2 > tamHash) { tamHash *= 2; hash.assign(tamHash, 0); for (uint32_t k = 0; k < de.size(); ++k) { uint32_t i = de[k] & (tamHash - 1); while (hash[i]) i = (i + 1) & (tamHash - 1); hash[i] = k + 1; } }
        const std::size_t o = vs.size(); vs.resize(o + stride); Byte* w = &vs[o]; bool g; const Byte* q = donde(f, 0, d, g); float v[3];
        for (unsigned k = 0; k < 3; ++k) { v[k] = k < f.p[0].n ? numero(q, f.p[0].tipo, ep, k, g) : 0; lo[k] = std::min(lo[k], v[k]), hi[k] = std::max(hi[k], v[k]); }
        std::memcpy(w, v, 12); w += 12;
        if (corta) { int16_t n[4]{0, 0, 16384, int16_t(3 * num)}; if (flags & native::ShapeNormal) { q = donde(f, 1, d, g); for (unsigned k = 0; k < 3; ++k) n[k] = int16_t(std::clamp(numero(q, f.p[1].tipo, en, k, g), -1.9f, 1.9f) * 16384); } std::memcpy(w, n, 8); w += 8; }
        for (unsigned k = 0; k < 2; ++k) if (t[k]) {
            const unsigned c = 4 + a.fuente[k]; q = donde(f, c, d, g); const Parte& x = f.p[c];
            if (fl[k]) { const float e = escalaDe(x); const float n[2]{numero(q, x.tipo, e, 0, g), x.n > 1 ? numero(q, x.tipo, e, 1, g) : 0}; std::memcpy(w, n, 8); w += 8; }
            else { const int16_t n[2]{int16_t(numero(q, x.tipo, 1, 0, g)), int16_t(x.n > 1 ? numero(q, x.tipo, 1, 1, g) : 0)}; std::memcpy(w, n, 4); w += 4; }
        }
        if (flags & native::ShapeColor) { q = donde(f, canal, d, g); colorDe(q, f.p[canal].tipo, g, w); }
        return yo;
    };
    static std::vector<uint32_t> cs; M.puntos = f.p[0].clase > 1 ? reinterpret_cast<const void*>(cp[0xA0]) : nullptr; unsigned masAlto = 0;
    while (p < fin) {
        const unsigned op = *p; if (!op) { ++p; continue; }
        if (op == 0x20 || op == 0x28 || op == 0x30 || op == 0x38) {
            if (p + 5 > fin) break;
            const uint32_t v = g32(p + 1); if (op == 0x20) { const unsigned r = (v & 0xFFF) / 12; if (r < 10) { mapa[r] = int16_t(v >> 16); numeroDe[r] = -1; cargadas |= 1u << r; } }
            p += 5; continue;
        }
        if (!esDibujo(op) || p + 3 > fin) break;
        const unsigned n = g16(p + 1), clase = op & 0xF8; const Byte* d = p + 3; if (d + n * f.tam > fin) { avisa("lista cortada\n"); break; }
        p = d + n * f.tam; if (clase >= 0xA8 && clase < 0xC0 && clase != 0xA0) continue;
        if (piel && tabla.size() - primera > 10) cierraGrupo();
        cs.clear(); for (unsigned i = 0; i < n; ++i, d += f.tam) { cs.push_back(vertice(d)); if (f.p[0].clase > 1) masAlto = std::max(masAlto, f.p[0].clase == 2 ? unsigned(d[f.sitio[0]]) : g16(d + f.sitio[0])); }
        if (de.size() > 65535) { avisa("malla de mas de 65535 vertices\n"); return false; }
        const auto tri = [&](unsigned x, unsigned y, unsigned z) { if (cs[x] == cs[y] || cs[y] == cs[z] || cs[x] == cs[z]) return; is.push_back(uint16_t(cs[x])); is.push_back(uint16_t(cs[y])); is.push_back(uint16_t(cs[z])); };
        if (clase == 0x90) for (unsigned i = 0; i + 2 < n; i += 3) tri(i, i + 1, i + 2);
        else if (clase == 0x98) for (unsigned i = 0; i + 2 < n; ++i) i & 1 ? tri(i + 1, i, i + 2) : tri(i, i + 1, i + 2);
        else if (clase == 0xA0) for (unsigned i = 1; i + 1 < n; ++i) tri(0, i, i + 1);
        else for (unsigned i = 0; i + 3 < n; i += 4) tri(i, i + 1, i + 2), tri(i, i + 2, i + 3);
    }
    if (!piel) tabla.assign(1, 0);
    cierraGrupo(); M.fin = p; std::memcpy(M.mapa, mapa, sizeof mapa); M.piel = piel; M.matrices = uint16_t(maximo + 1); M.modelo = nullptr;
    M.tamPuntos = M.puntos ? (masAlto + 1) * cp[0xB0] : 0; if (is.empty()) return true;
    if (tabla.size() > 65535) return false;
    const uint32_t o0 = (sizeof(native::Model) + 15) & ~15u, og = o0 + sizeof(native::Shape), ot = og + uint32_t(grupos.size() * sizeof(native::Group)), ov = (ot + uint32_t(tabla.size()) * 2 + 127) & ~127u, oi = (ov + uint32_t(vs.size()) + 127) & ~127u, todo = oi + uint32_t(is.size()) * 2;
    auto* b = static_cast<Byte*>(sw::lineal(todo)); if (!b) { ++cuenta.sinSitio; return false; }
    std::memset(b, 0, ot); auto* m = reinterpret_cast<native::Model*>(b); m->magic = native::kModelMagic; m->version = native::kVersion; m->size = todo; m->shapeCount = 1; m->shapes = o0; m->groups = og; m->matrixTable = ot;
    auto& s = *reinterpret_cast<native::Shape*>(b + o0); s.matrixKind = 0; s.stride = Byte(stride); s.flags = flags; s.vertices = ov; s.vertexCount = uint32_t(de.size()); s.indices = oi; s.indexCount = uint32_t(is.size()); s.groupCount = uint16_t(grupos.size()); s.textureStep[0] = paso[0], s.textureStep[1] = paso[1];
    if (!piel) { for (unsigned k = 0; k < 3; ++k) s.origin[k] = (lo[k] + hi[k]) / 2, s.extent[k] = (hi[k] - lo[k]) / 2; for (std::size_t i = 0; i < vs.size(); i += stride) { float v[3]; std::memcpy(v, &vs[i], 12); for (unsigned k = 0; k < 3; ++k) v[k] -= s.origin[k]; std::memcpy(&vs[i], v, 12); } }
    std::memcpy(b + og, grupos.data(), grupos.size() * sizeof(native::Group)); std::memcpy(b + ot, tabla.data(), tabla.size() * 2); std::memcpy(b + ov, vs.data(), vs.size()); std::memcpy(b + oi, is.data(), is.size() * 2);
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(b), todo);
    apunta(p - 1); if (M.puntos) apunta(M.puntos);
    M.modelo = m; M.bytes = todo; gBytesMallas += todo; ++cuenta.hechas;
    return true;
}
const Matrix* gCopiaMatrices; const void* gCopiaDe; unsigned gCopiaN, gCopiaPaso = ~0u;
// A run of matrix loads and draws in a list; returns where it ends.
const Byte* tirada(const Byte* p, const Byte* fin) {
    const Byte* q = p; while (q < fin && (!*q || *q == 0x20 || *q == 0x28 || *q == 0x30 || *q == 0x38)) q += *q ? 5 : 1;
    if (q >= fin || !esDibujo(*q)) return q;
    const Formato& f = formato(*q & 7); if (!f.p[0].clase) return fin;
    const Aspecto* a = aspecto(); const bool luz = xr[0x0E + a->canal] & 2 || xr[0x10 + a->canal] & 2; bool deNormal = false;
    for (unsigned u = 0; u < 3; ++u) deNormal |= a->look.unit[u] < 8 && (a->look.coordinate[u].generator == native::Generator::Normal || a->look.coordinate[u].generator == native::Generator::Light);
    Huella h; h.mete(uint32_t(p)); h.mete(uint32_t(fin - p)); h.mete(f.vcd0), h.mete(f.vcd1); h.mete(f.vat[0]), h.mete(f.vat[1]), h.mete(f.vat[2]);
    h.mete(uint32_t(a->canal) | uint32_t(a->fuente[0]) << 8 | uint32_t(a->fuente[1]) << 16 | uint32_t(luz || deNormal) << 24);
    for (unsigned i = 0; i < 12; ++i) if (f.p[i].clase > 1 && (i < 1 || (i == 1 && (luz || deNormal)) || i == 2u + a->canal || (i >= 4 && (i - 4u == a->fuente[0] || i - 4u == a->fuente[1])))) h.mete(cp[0xA0 + i]), h.mete(cp[0xB0 + i]);
    if (f.pn && esDibujo(*p)) for (const int16_t r : ranura) h.mete(uint32_t(r));
    auto [it, nueva] = gMallas.try_emplace(h.vale()); Malla& M = it->second;
    if (!nueva && M.mirada != render::step()) { M.mirada = render::step(); if (M.puntos && M.tamPuntos && muestra(M.puntos, M.tamPuntos) != M.muestra) { gBytesMallas -= M.bytes; sw::sueltaLuego(M.modelo); M = {}; nueva = true; } }
    if (!nueva && M.deFuera) for (unsigned r = 0; r < 10; ++r) if (M.deFuera >> r & 1 && M.antes[r] != ranura[r]) { gBytesMallas -= M.bytes; sw::sueltaLuego(M.modelo); M = {}; nueva = true; break; } // It used matrices loaded before it, and they are others now
    if (nueva) {
        M = {}; if (!hazMalla(M, f, *a, p, fin, luz || deNormal)) { gMallas.erase(it); return fin; }
        M.muestra = M.puntos && M.tamPuntos ? muestra(M.puntos, M.tamPuntos) : 0; M.mirada = render::step();
    }
    M.usada = render::step(); ++cuenta.mallas;
    if (M.modelo && (bp[0] >> 14 & 3) != 3 && ojo()) {
        const Aspecto* b; const Surface* s = superficie(b); auto* pose = keep<Pose>(); if (gVuelca) vuelca("M", *q, M.bytes, b, s);
        if (s && pose) {
            const Matrix* m;
            if (M.piel) {
                const void* de = reinterpret_cast<const void*>(cp[0xAC]);
                if (gCopiaDe != de || gCopiaN < M.matrices || gCopiaPaso != render::step() || (cp[0xBC] == 48 && std::memcmp(gCopiaMatrices, de, M.matrices * 48))) { auto* c = keep<Matrix>(M.matrices); if (!c) return M.fin; const unsigned salto = cp[0xBC] ? cp[0xBC] : 48; for (unsigned i = 0; i < M.matrices; ++i) std::memcpy(&c[i], static_cast<const Byte*>(de) + i * salto, 48); gCopiaMatrices = c; gCopiaDe = de; gCopiaN = M.matrices; gCopiaPaso = render::step(); }
                m = gCopiaMatrices;
            } else { auto* c = keep<Matrix>(); if (!c) return M.fin; *c = matrizXf(cp[0x30] & 63); m = c; }
            *pose = {m, nullptr, nullptr, uint16_t(M.piel ? M.matrices : 1), true, false, 0, 0};
            if (gVuelca) {
                const auto& f0 = *reinterpret_cast<const native::Shape*>(reinterpret_cast<const Byte*>(M.modelo) + M.modelo->shapes); const float* o = f0.origin; const Matrix& k = *m; float c[3]; for (unsigned r = 0; r < 3; ++r) c[r] = k.m[r][0] * o[0] + k.m[r][1] * o[1] + k.m[r][2] * o[2] + k.m[r][3];
                OSReport("  piel%d n%u idx%u ojo (%.0f %.0f %.0f) ext %.0f %.0f %.0f esc %.3f P%d %.3f %.3f %.3f %.3f %.5f %.3f reg%x\n", M.piel, M.matrices, unsigned(f0.indexCount), double(c[0]), double(c[1]), double(c[2]), double(f0.extent[0]), double(f0.extent[1]), double(f0.extent[2]), double(std::sqrt(k.m[0][0] * k.m[0][0] + k.m[1][0] * k.m[1][0] + k.m[2][0] * k.m[2][0])),
                         int(xr[0x26]), double(xf_f(0x20)), double(xf_f(0x21)), double(xf_f(0x22)), double(xf_f(0x23)), double(xf_f(0x24)), double(xf_f(0x25)), cp[0x30]);
            }
            if (gVuelca && M.piel) { // Triangles stretched between two matrices
                const auto* b = reinterpret_cast<const Byte*>(M.modelo); const auto& sh = *reinterpret_cast<const native::Shape*>(b + M.modelo->shapes); const auto* gr = reinterpret_cast<const native::Group*>(b + M.modelo->groups); const auto* tb = reinterpret_cast<const uint16_t*>(b + M.modelo->matrixTable); const auto* ix = reinterpret_cast<const uint16_t*>(b + sh.indices); unsigned largos = 0;
                for (unsigned g = 0; g < sh.groupCount; ++g) for (unsigned i = gr[g].firstIndex; i < gr[g].firstIndex + gr[g].indexCount; i += 3) {
                    float q[3][3]; unsigned mm[3]; for (unsigned k = 0; k < 3; ++k) { const Byte* v = b + sh.vertices + ix[i + k] * sh.stride; float f[3]; int16_t n[4]; std::memcpy(f, v, 12); std::memcpy(n, v + 12, 8); mm[k] = tb[gr[g].firstMatrix + unsigned(n[3]) / 3]; const Matrix& x = m[mm[k]]; for (unsigned r = 0; r < 3; ++r) q[k][r] = x.m[r][0] * f[0] + x.m[r][1] * f[1] + x.m[r][2] * f[2] + x.m[r][3]; }
                    const auto lado = [&](unsigned a1, unsigned b1) { float t = 0; for (unsigned r = 0; r < 3; ++r) t += (q[a1][r] - q[b1][r]) * (q[a1][r] - q[b1][r]); return t; };
                    const float x = lado(0, 1), y = lado(1, 2), z = lado(0, 2), mn = std::min({x, y, z}), mx = std::max({x, y, z}); if (mx > 1e6f && mn < mx * 0.01f && largos++ < 3) OSReport("LARGO lista %p n%u de %u mats %u %u %u largo %.0f: (%.0f %.0f %.0f) (%.0f %.0f %.0f)\n", M.fin, i / 3, sh.indexCount / 3, mm[0], mm[1], mm[2], double(std::sqrt(mx)), double(q[0][0]), double(q[0][1]), double(q[0][2]), double(q[1][0]), double(q[1][1]), double(q[1][2])); }
                if (largos) OSReport("LARGOS %u fuera %x matrices %u\n", largos, M.deFuera, M.matrices);
            }
            mesh(s, pose, *M.modelo, 0);
        }
    }
    std::memcpy(ranura, M.mapa, sizeof ranura);
    return M.fin;
}

// ---- Commands ----
void copia(uint32_t v) {
    if (gVuelca) OSReport("C %s%s f%u a %05x de %u,%u %ux%u z%06x c%02x%06x pe%x z%x\n", v >> 14 & 1 ? "PANT" : "tex", v >> 11 & 1 ? " limpia" : "", (v >> 4 & 7) | (v >> 3 & 1) << 3, bp[0x4B], bp[0x49] & 0x3FF, bp[0x49] >> 10 & 0x3FF, (bp[0x4A] & 0x3FF) + 1, (bp[0x4A] >> 10 & 0x3FF) + 1, bp[0x51], bp[0x4F], bp[0x50], bp[0x41], bp[0x40]);
    if (v >> 14 & 1) { // To the screen
        anchoEfb = float((bp[0x4A] & 0x3FF) + 1), altoEfb = float((bp[0x4A] >> 10 & 0x3FF) + 1);
        fondo = (bp[0x4F] & 255) << 24 | (bp[0x50] >> 8 & 255) << 16 | (bp[0x50] & 255) << 8 | (bp[0x4F] >> 8 & 255);
        abrePaso(); endStep(); enPaso = false; ++gPasos; swPasos = gPasos; gCopiaPaso = ~0u;
        if (swConRastro && gPasos % 60 == 0) { // How bright the upper screen is
            static std::vector<Byte> foto(render::kCaptureBytes); const bool hay = render::capture(foto.data()); unsigned masBrillo = 0, claros = 0; if (hay) for (const Byte b : foto) masBrillo = std::max<unsigned>(masBrillo, b), claros += b > 24;
            OSReport("brillo paso %u: %u, claros %u, sueltos %u, alfa %u\n", gPasos, masBrillo, claros, cuenta.sueltos, gAlfa); gAlfa = 0;
            swFoto(foto.data(), foto.size(), gPasos);
        }
        if (gVuelca) swImagen(false); gVuelca = swConRastro && gPasos % 600 == 0; if (gVuelca) swImagen(true);
        if (gPasos % 300 == 0) { const Numbers n = numbers(); OSReport("paso %u (%u tri fuera): %u sueltos %u mallas, %u hechas, %u sin sitio; %u dibujos %u triangulos, texturas %u KB mallas %u KB (quedan %u), aspectos %u, GPU %d us CPU %d us\n", gPasos, n.culledTriangles, cuenta.sueltos, cuenta.mallas, cuenta.hechas, cuenta.sinSitio, n.draws, n.triangles, sw::bytesTexturas() / 1024, gBytesMallas / 1024, unsigned(linearSpaceFree() / 1024), unsigned(gAspectos.size()), int(n.gpuMs * 1000), int(n.buildMs * 1000)); }
        cuenta = {};
        return;
    }
    // To an image. Not made yet: what was drawn for it goes, and who shows it gets a white one.
    const auto d = std::uintptr_t(direccion(bp[0x4B])); bool esta = false; for (Copiada& c : gCopiadas) if (c.donde == d) c.paso = render::step(), esta = true; if (!esta) gCopiadas.push_back({d, render::step()});
    // Emptying obeys the masks of the moment and only touches the copied part: most copies of this game empty nothing.
    const bool vacia = v >> 11 & 1 && bp[0x41] >> 3 & 1, entera = (bp[0x4A] & 0x3FF) + 1 >= 600 && (bp[0x4A] >> 10 & 0x3FF) + 1 >= 440;
    const int de[2]{int(bp[0x49] & 0x3FF), int(bp[0x49] >> 10 & 0x3FF)}, hasta[2]{de[0] + int(bp[0x4A] & 0x3FF) + 1, de[1] + int(bp[0x4A] >> 10 & 0x3FF) + 1};
    if (vacia && enPaso && parte.abierta && parte.caja[0] >= de[0] && parte.caja[1] >= de[1] && parte.caja[2] <= hasta[0] && parte.caja[3] <= hasta[1]) { marca = parte.marca; render::rewind(marca); parte.abierta = false; sucioOjo = true; }
    else if (vacia && entera && enPaso) { render::rewind(marca); parte.abierta = false; sucioOjo = true; }
    else if (enPaso) marca = render::mark();
}
void ponBp(uint32_t v) {
    const unsigned r = v >> 24; v &= 0xFFFFFF; if (r == 0xFE) { mascara = v; return; }
    if (r >= 0xE0 && r < 0xE8) { uint32_t& x = (v >> 23 & 1 ? konst : registro)[(r - 0xE0) / 2][r & 1]; if (x != v) x = v, sucioMaterial = true; mascara = 0xFFFFFF; return; }
    v = (bp[r] & ~mascara) | (v & mascara); mascara = 0xFFFFFF;
    if (r == 0x52) { copia(v); return; }
    if (r == 0x64) { paletaSiguiente = direccion(v); return; }
    if ((r & 0xDC) == 0x94) nativas[(r & 3) | (r >> 3 & 4)].hay = false, sucioMaterial = true;
    if (r == 0x65) { paletas[v & 31] = {paletaSiguiente, v >> 5}; sucioMaterial = true; return; }
    if (bp[r] == v) return;
    bp[r] = v; if (r == 0x59 || r == 0x20 || r == 0x21) sucioOjo = true; else sucioMaterial = true;
    if (r == 0 || (r >= 0x28 && r < 0x30) || r == 0x41 || (r >= 0xC0 && r < 0xE0) || r >= 0xF3) sucioAspecto = true;
}
void ponXf(unsigned a, uint32_t v) {
    if (a >= 0x1000) { if (a >= 0x1060) return; a -= 0x1000; if (xr[a] == v) return; xr[a] = v; if (a >= 0x1A && a <= 0x26) sucioOjo = true; else { sucioMaterial = true; if (a >= 0x0E) sucioAspecto = true; } return; }
    if (a >= 0x700) return;
    if (xf[a].u == v) return; xf[a].u = v; if (a >= 0x78) sucioMaterial = true;
}
void ponXfs(unsigned a, const uint32_t* v, unsigned n) { for (unsigned i = 0; i < n; ++i) ponXf(a + i, v[i]); if (a < 120 && a / 12 < 10) ranura[a / 12] = -1; }
void ponCp(unsigned r, uint32_t v) { if (cp[r] == v) return; cp[r] = v; if (r == 0x30 || r == 0x40) sucioMaterial = true; }
void ponNiebla(unsigned tipo, const Byte* color, const float* f) { // From, to, near and far
    niebla.tipo = tipo, std::memcpy(niebla.color, color, 3), niebla.color[3] = 255, niebla.a = f[0], niebla.b = f[1], niebla.cerca = f[2], niebla.lejos = f[3]; sucioAspecto = sucioMaterial = true;
}
void ponNativa(unsigned mapa, const native::Image& i) { nativas[mapa & 7] = {true, i}; sucioMaterial = true; }
const Byte* indice(const Byte* p) { // One load of a matrix by its number in an array
    const unsigned op = *p; const uint32_t v = g32(p + 1); const unsigned a = v & 0xFFF, n = (v >> 12 & 15) + 1, i = v >> 16, c = 12 + (op - 0x20) / 8;
    if (const auto* de = reinterpret_cast<const Byte*>(cp[0xA0 + c])) { const Byte* q = de + i * cp[0xB0 + c]; for (unsigned k = 0; k < n; ++k) { uint32_t x; std::memcpy(&x, q + 4 * k, 4); ponXf(a + k, x); } }
    if (op == 0x20 && a / 12 < 10) ranura[a / 12] = int16_t(i);
    return p + 5;
}
void lee(const Byte* p, const Byte* fin, bool lista) {
    while (p < fin) {
        const unsigned op = *p;
        if (op == 0 || op == 0x48) { ++p; continue; }
        if (esDibujo(op)) {
            if (lista) { p = tirada(p, fin); continue; }
            const Formato& f = formato(op & 7); const unsigned n = g16(p + 1); sueltos(op, f, n, p + 3); p += 3 + n * f.tam; continue;
        }
        switch (op) {
        case 0x61: ponBp(g32(p + 1)); p += 5; break;
        case 0x08: ponCp(p[1], g32(p + 2)); p += 6; break;
        case 0x10: { const uint32_t h = g32(p + 1); const unsigned n = (h >> 16 & 15) + 1; uint32_t v[16]; p += 5; for (unsigned i = 0; i < n; ++i, p += 4) v[i] = g32(p); ponXfs(h & 0xFFFF, v, n); break; }
        case 0x20: case 0x28: case 0x30: case 0x38: if (lista && op == 0x20) { const Byte* q = p; while (q < fin && (!*q || *q == 0x20 || *q == 0x28 || *q == 0x30 || *q == 0x38)) q += *q ? 5 : 1; if (q < fin && esDibujo(*q)) { if (!formato(*q & 7).pn) while (p < q) p = *p ? indice(p) : p + 1; p = tirada(p, fin); break; } } p = indice(p); break;
        case 0x40: { const auto* d = reinterpret_cast<const Byte*>(g32(p + 1)); const uint32_t n = g32(p + 5); p += 9; if (!lista && d) lee(d, d + n, true); break; }
        case kOrdenPropia:
            if (p[1] == kNiebla) { float f[4]; for (unsigned i = 0; i < 4; ++i) f[i] = std::bit_cast<float>(g32(p + 6 + 4 * i)); ponNiebla(p[2], p + 3, f); p += 22; break; }
            if (p[1] == kImagen) { uint32_t v[8]; for (unsigned i = 0; i < 8; ++i) v[i] = g32(p + 3 + 4 * i); ponNativa(p[2], std::bit_cast<native::Image>(v)); p += 35; break; }
            [[fallthrough]];
        default: avisa("orden %02x desconocida en %p (%s, faltan %u)\n", op, p, lista ? "lista" : "cola", unsigned(fin - p)); return;
        }
    }
}

// ---- Looks need a deep stack: the game's thread takes this one while it reads ----
// A thread of its own had to be woken up and waited for at every shape of the game's models: 9 us each time.
constexpr unsigned kPila = 256 * 1024;
LightLock gCerrojo = 1; const Byte *gDe, *gA; bool gListo; Byte* gPila;
void leeAqui() { lee(gDe, gA, false); }
__attribute__((naked, noinline)) void enPila(void (*)(), void*) { asm("push {r4, lr}\n mov r4, sp\n mov sp, r1\n blx r0\n mov sp, r4\n pop {r4, pc}"); }
}
bool sw::sueltaMallas(unsigned paso) {
    bool algo = false;
    for (auto i = gMallas.begin(); i != gMallas.end();) { auto s = std::next(i); if (i->second.modelo && paso - i->second.usada > 3) { gBytesMallas -= i->second.bytes; linearFree(i->second.modelo); gMallas.erase(i); algo = true; } i = s; }
    return algo;
}
extern "C" {
void swColaLee(const unsigned char* de, const unsigned char* a) {
    static bool puesto; if (!puesto) {
        const Aparte aparte;
        puesto = true;
        if (!render::start([](const char* l) { OSReport("%s", l); })) { OSReport("no arranca el dibujo\n"); return; }
        gPila = static_cast<Byte*>(memalign(8, kPila)); gListo = gPila != nullptr;
    }
    if (!gListo) return;
    { const Aparte aparte; LightLock_Lock(&gCerrojo); gDe = de, gA = a; enPila(leeAqui, gPila + kPila); LightLock_Unlock(&gCerrojo); }
    swPerfil(swPasos);
}
// Registers when nothing waits in the queue (gx.cpp): the same as reading them from it.
void swBp(uint32_t v) { ponBp(v); }
void swCp(uint32_t r, uint32_t v) { ponCp(r, v); }
void swXf(uint32_t a, const void* v, uint32_t n) { ponXfs(a, static_cast<const uint32_t*>(v), n); }
void swNiebla(uint32_t tipo, const unsigned char* color, const float* f) { ponNiebla(tipo, color, f); }
void swNativa(uint32_t mapa, const void* imagen) { ponNativa(mapa, *static_cast<const native::Image*>(imagen)); }
void swNativo(void) {
    if (swHayDibujo || !enPaso) {
        swVacia(); if (!gListo) { swColaLee(nullptr, nullptr); if (!gListo) return; }
        const Aparte aparte; LightLock_Lock(&gCerrojo); abrePaso(); LightLock_Unlock(&gCerrojo);
    }
    parte.abierta = false; sucioOjo = sucioMaterial = true; // Its eye and its images are set again when this reader draws the next time
}
// The native models of nw4r::g3d. A texture that GX still describes, as an image of the PICA for this step.
void swImagenGx(void* im, const void* datos, uint32_t tam, uint32_t formato, uint32_t modo, uint32_t lod, int sesgo, uint32_t mip) {
    auto& i = *static_cast<native::Image*>(im); i = {}; const Aparte aparte; LightLock_Lock(&gCerrojo);
    if (const native::Image* base = sw::textura({datos, tam & 0xFFFFF, Byte(formato), 0, Byte(mip ? 1 + ((lod >> 8 & 255) + 15) / 16 : 1), nullptr, 0})) {
        apunta(datos); i = *base; i.data += std::int32_t(reinterpret_cast<const Byte*>(base) - static_cast<const Byte*>(im));
        i.wrapS = modo & 3, i.wrapT = modo >> 2 & 3, i.magFilter = modo >> 4 & 1; const unsigned mi = modo >> 5 & 7; i.minFilter = Byte(mi > 5 ? mi - 6 : mi);
        if (mi < 2) i.levels = 1; else i.levelBias = int16_t(sesgo * 100 / 32);
    }
    LightLock_Unlock(&gCerrojo);
}
// A shape of theirs with whatever the registers say.
void swForma(const void* modelo, unsigned numero, const void* pose) {
    if (!gListo) return;
    swVacia(); const Aparte aparte; LightLock_Lock(&gCerrojo); const Aspecto* a; if (ojo()) if (const Surface* s = superficie(a)) mesh(s, static_cast<const Pose*>(pose), *static_cast<const native::Model*>(modelo), numero); LightLock_Unlock(&gCerrojo);
}
// What the CPU wrote goes to the memory the GPU reads.
void swAlaGpu(const void* p, unsigned long n) {
    // Only complete BRRES files are eligible for the renderer's VRAM cache.
    if (R_SUCCEEDED(svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(p), n)))
        render::fileLoaded(p, n);
}
void swEsfera(const void* donde, int lado, const void* cual, unsigned version) { const Aparte aparte; LightLock_Lock(&gCerrojo); sw::esfera(donde, unsigned(lado), cual, version); LightLock_Unlock(&gCerrojo); }
void swOlvida(const void* p, unsigned long n) {
    if (!gListo || n < 64) return;
    render::memoryTaken(p, n); // Independent of the old GX page map.
    const auto a = std::uintptr_t(p); bool hay = false; for (auto k = a >> 12; k <= (a + n - 1) >> 12 && !hay; ++k) hay = gPaginas[k >> 5 & 0x1FFF] >> (k & 31) & 1;
    if (!hay) return;
    const Aparte aparte;
    for (auto k = (a + 4095) >> 12; k < (a + n) >> 12; ++k) gPaginas[k >> 5 & 0x1FFF] &= ~(1u << (k & 31));
    LightLock_Lock(&gCerrojo); sw::olvidaTexturas(a, a + n);
    for (auto i = gMallas.begin(); i != gMallas.end();) { auto s = std::next(i); const auto q = std::uintptr_t(i->second.fin), r = std::uintptr_t(i->second.puntos); if ((q > a && q <= a + n) || (r >= a && r < a + n)) { gBytesMallas -= i->second.bytes; sw::sueltaLuego(i->second.modelo); gMallas.erase(i); } i = s; }
    LightLock_Unlock(&gCerrojo);
}
}
