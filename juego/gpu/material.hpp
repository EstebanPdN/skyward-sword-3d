// The colour stages of the Wii (registers of the pixel and transform units) as a look of the PICA's combiners.
// Shared by the game (gpu.cpp) and by the tool that prepares the looks on the Mac (herramienta_aspectos.cpp).
#pragma once
#include "../../convert/src/look.hpp"
#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <string>
namespace aspectos {
using Byte = std::uint8_t; namespace wc = ww::convert;
struct Aspecto { native::Look look; bool vale; Byte canal, fuente[2]; }; // canal: which colour channel; fuente: the two coordinate sets of the vertices
// The registers a look depends on: bp 0, F3, 41, 40, C0-DF, 28-2F, F6-FD; xr 40-47, 0E-11; the fog's kind.
struct Registros { uint32_t modo, alfa, mezcla, z, etapa[32], orden[8], konst[8], coord[8], canal[4], niebla; };
constexpr unsigned kPalabras = sizeof(Registros) / 4;
constexpr uint32_t kMagia = 0x32415753; // "SWA2": changes with anything that changes the looks
struct Entrada { uint64_t clave; Aspecto a; };
inline uint32_t mezcla(uint32_t h, uint32_t v) { return (std::rotl(h, 5) ^ v) * 0x9E3779B1u; }
struct Huella { uint32_t a = 0x811C9DC5, b = 0x1234567; void mete(uint32_t v) { a = mezcla(a, v); b = (b ^ v) * 16777619u + (v >> 13); } uint64_t vale() const { return uint64_t(a) << 32 | b; } };
inline unsigned etapas(const Registros& r) { return (r.modo >> 10 & 15) + 1; }
inline uint64_t clave(const Registros& r) {
    Huella h; const unsigned n = etapas(r);
    h.mete(r.modo & 0x3C0F); h.mete(r.alfa); h.mete(r.mezcla & 0xF03 ? r.mezcla & 0xFE3 : 0); h.mete((r.niebla & 7) != 0);
    for (unsigned k = 0; k < 2 * n; ++k) h.mete(r.etapa[k]);
    for (unsigned k = 0; k < (n + 1) / 2; ++k) h.mete(r.orden[k]);
    for (unsigned k = 0; k < 8; ++k) h.mete(r.konst[k] & (k < (n + 1) / 2 ? 0xFFFFFF : 15));
    for (unsigned k = 0; k < (r.modo & 15); ++k) h.mete(r.coord[k & 7] & 0xFFE);
    for (unsigned k = 0; k < 4; ++k) h.mete(r.canal[k] & 0x43);
    return h.vale();
}
inline wc::Material materialDe(const Registros& r, Byte& canal) {
    wc::Material t; const uint32_t alpha = r.alfa, z = r.z, b = r.mezcla;
    t.alphaTest = {Byte(alpha >> 16 & 7), Byte(alpha), Byte(alpha >> 22 & 3), Byte(alpha >> 19 & 7), Byte(alpha >> 8)};
    t.depth = {Byte(z & 1), Byte(z >> 1 & 7), Byte(z >> 4 & 1)};
    t.blend = {Byte(b >> 11 & 1 ? 3 : b & 1 ? 1 : b >> 1 & 1 ? 2 : 0), Byte(b >> 8 & 7), Byte(b >> 5 & 7), Byte(b >> 12 & 15)};
    t.fog.type = Byte(r.niebla & 7);
    const unsigned n = etapas(r); bool usa[2]{};
    for (unsigned k = 0; k < n; ++k) { const unsigned c = r.orden[k / 2] >> (k & 1 ? 19 : 7) & 7; if (c < 2) usa[c] = true; }
    canal = !usa[0] && usa[1];
    for (unsigned c = 0; c < 2; ++c) for (unsigned a = 0; a < 2; ++a) {
        const uint32_t k = r.canal[c + 2 * a];
        t.channel[c * 2 + a] = {Byte(k >> 1 & 1), Byte(k & 1), 0, Byte(k >> 7 & 3), 0, Byte(k >> 6 & 1)};
    }
    if (canal) std::swap(t.channel[0], t.channel[2]), std::swap(t.channel[1], t.channel[3]);
    for (unsigned k = 0; k < 4; ++k) { const uint32_t rg = r.konst[k * 2], ba = r.konst[k * 2 + 1]; t.swapTable[k] = {Byte(rg & 3), Byte(rg >> 2 & 3), Byte(ba & 3), Byte(ba >> 2 & 3)}; }
    for (unsigned k = 0; k < n; ++k) {
        const uint32_t orden = r.orden[k / 2] >> (k & 1 ? 12 : 0), elige = r.konst[k / 2] >> (k & 1 ? 14 : 4), c = r.etapa[k * 2], a = r.etapa[k * 2 + 1];
        wc::Order w; w.map = w.coordinate = 0xFF;
        if (orden >> 6 & 1) w.map = Byte(orden & 7), w.coordinate = Byte(orden >> 3 & 7);
        const unsigned q = orden >> 7 & 7; w.channel = q == canal ? 4 : q < 2 ? 5 : q == 7 ? 0xFF : Byte(q + 2);
        t.orders.push_back(w);
        wc::Stage s;
        const auto calc = [](uint32_t x, Byte& op, Byte& bias, Byte& scale, Byte& clamp, Byte& to) {
            op = x >> 18 & 1, bias = x >> 16 & 3, scale = x >> 20 & 3, clamp = x >> 19 & 1, to = x >> 22 & 3;
            if (bias == 3) op = Byte(8 + op + scale * 2), bias = 0, scale = 0;
        };
        s.color = {Byte(c >> 12 & 15), Byte(c >> 8 & 15), Byte(c >> 4 & 15), Byte(c & 15)}; calc(c, s.colorOp, s.colorBias, s.colorScale, s.colorClamp, s.colorOut);
        s.alpha = {Byte(a >> 13 & 7), Byte(a >> 10 & 7), Byte(a >> 7 & 7), Byte(a >> 4 & 7)}; calc(a, s.alphaOp, s.alphaBias, s.alphaScale, s.alphaClamp, s.alphaOut);
        t.stages.push_back(s); t.swaps.push_back({Byte(a & 3), Byte(a >> 2 & 3)});
        t.konstColor.push_back(Byte(elige & 31)); t.konstAlpha.push_back(Byte(elige >> 5 & 31));
    }
    return t;
}
// De dónde sale la coordenada de cada imagen: de los vértices (dos conjuntos como mucho: fuente), de su sitio, su normal o la luz.
inline void coloca(const Registros& r, native::Look& l, Byte (&fuente)[2], std::string& aviso, bool tres = false) {
    for (unsigned u = 0; u < 3; ++u) {
        native::LookCoordinate& x = l.coordinate[u]; if (l.unit[u] == native::U_None || l.unit[u] == native::U_FogRamp) continue;
        const unsigned k = x.source & 7; const uint32_t g = r.coord[k]; const unsigned fila = g >> 7 & 31, clase = g >> 4 & 7;
        x.matrix = Byte(k); x.projective = 0;
        if (clase >= 2) { x.generator = native::Generator::Light; l.flags |= native::LookLit; }
        else if (fila == 0 || fila == 1) { x.generator = fila ? native::Generator::Normal : native::Generator::Position; x.projective = g >> 1 & 1; }
        else {
            const Byte de = fila >= 5 ? Byte(fila - 5) : 0; unsigned s = fuente[0] == 0xFF || fuente[0] == de ? 0 : 1;
            if (s && fuente[1] != 0xFF && fuente[1] != de) {
                // Only a model's third texture unit can read the extra pair packed into v3.zw.
                if (tres && u == 2) { x.generator = native::Generator::Texture2; continue; }
                aviso += "three coordinates of the vertices; ";
            }
            if (fuente[s] == 0xFF) fuente[s] = de;
            x.generator = s ? native::Generator::Texture1 : native::Generator::Texture0;
        }
    }
    if (l.coordinate[1].projective && !l.coordinate[0].projective) aviso += "unit 1 does not divide; ";
}
// contiene: lo que hay en sus imágenes y colores, para elegir de cuál se prescinde si no caben. exacto: si no caben, nada.
inline Aspecto compila(const Registros& r, std::string& aviso, const wc::Contents* contiene = nullptr, bool exacto = false, bool tres = false) {
    Aspecto a{}; const wc::Program p = wc::programOf(materialDe(r, a.canal)); const wc::CompiledLook c = exacto ? wc::compileExactly(p) : wc::compileLook(p, contiene); aviso = c.problem;
    a.look = c.look; a.vale = c.look.stageCount != 0; a.fuente[0] = a.fuente[1] = 0xFF;
    coloca(r, a.look, a.fuente, aviso, tres);
    return a;
}
// En dos pasadas (look.hpp). modo: 0 no se puede; la segunda 1 suma, 2 multiplica, 3 resta.
struct EnDos { Aspecto resto; native::Look encima; Byte modo; };
inline EnDos compilaEnDos(const Registros& r, std::string& aviso, const wc::Contents& contiene) {
    EnDos d{}; const wc::CompiledPair c = wc::compileInTwo(wc::programOf(materialDe(r, d.resto.canal)), contiene, r.mezcla & 1);
    if (!c.rest.look.stageCount) return d;
    d.resto.look = c.rest.look; d.resto.vale = true; d.resto.fuente[0] = d.resto.fuente[1] = 0xFF; d.encima = c.apart.look;
    coloca(r, d.resto.look, d.resto.fuente, aviso, true); coloca(r, d.encima, d.resto.fuente, aviso);
    if (aviso.empty()) d.modo = c.how;
    aviso = c.rest.problem + (aviso.empty() ? "" : "; " + aviso);
    return d;
}
} // namespace aspectos
