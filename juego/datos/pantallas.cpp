// Las pantallas del juego (materiales, imágenes y letras) en el formato de la PICA. Es la biblioteca de pantallas.py: lee lo del disco, en el orden
// de bytes de la Wii, y escribe lo que leen nw4r::lyt y nw4r::ut en la consola (port/pantalla.hpp).
#include "../../convert/src/etc1.hpp"
#include "../../convert/src/image.hpp"
#include "../../convert/src/look.hpp"
#include "../../convert/src/source_files.hpp"
#include "../nativo/include/port/pantalla.hpp"
#include "render/hand.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
namespace {
namespace wc = ww::convert; namespace h = render::hand; using Byte = std::uint8_t; using std::uint16_t; using std::uint32_t; using native::PixelFormat; using namespace port::pantalla;
uint32_t W(const Byte* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint16_t H(const Byte* p) { return uint16_t(p[0] << 8 | p[1]); }
struct Sale { // Un archivo que crece, en el orden de bytes de la consola
    std::vector<Byte> b;
    uint32_t n() const { return uint32_t(b.size()); }
    void alinea(unsigned a) { b.resize((b.size() + a - 1) / a * a); }
    void w(uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(Byte(v >> 8 * i)); }
    void h(uint16_t v) { b.push_back(Byte(v)), b.push_back(Byte(v >> 8)); }
    void pon(uint32_t d, uint32_t v) { std::memcpy(b.data() + d, &v, 4); }
    void crudo(const void* p, std::size_t t) { b.insert(b.end(), static_cast<const Byte*>(p), static_cast<const Byte*>(p) + t); }
    void ws(const Byte* p, unsigned t) { while (t--) w(W(p)), p += 4; }
    long entrega(Byte* a, long cabe) const { if (long(b.size()) > cabe) return -1; std::memcpy(a, b.data(), b.size()); return long(b.size()); }
};
long avisa(char* a, long cabe, const std::string& s) { if (cabe) std::snprintf(a, std::size_t(cabe), "%s", s.c_str()); return -1; }

// ---- Materiales ----

native::Compare compara(unsigned gx) { using C = native::Compare; constexpr C t[8]{C::Never, C::Less, C::Equal, C::LessEqual, C::Greater, C::NotEqual, C::GreaterEqual, C::Always}; return t[gx & 7]; }
native::Factor factor(unsigned gx, bool fuente) {
    using F = native::Factor; const F t[8]{F::Zero, F::One, fuente ? F::Destination : F::Source, fuente ? F::OneMinusDestination : F::OneMinusSource, F::SourceAlpha, F::OneMinusSourceAlpha, F::DestinationAlpha, F::OneMinusDestinationAlpha};
    return t[gx & 7];
}
native::PixelState pixeles(const wc::Material& m, std::string& que) {
    const auto& a = m.alphaTest; uint32_t prueba = native::alphaWord(native::Compare::Always, 0);
    const auto siempre = [](unsigned c, unsigned r) { return c == 7 || (c == 3 && r == 255) || (c == 6 && r == 0); }; const bool s0 = siempre(a.compare0, a.reference0), s1 = siempre(a.compare1, a.reference1);
    if (a.op == 0 && !(s0 && s1)) { if (!s0 && !s1) que += "x: dos comparaciones de alfa; "; prueba = s0 ? native::alphaWord(compara(a.compare1), a.reference1) : native::alphaWord(compara(a.compare0), a.reference0); }
    else if (a.op != 0 && !s0 && !s1) que += "comparación de alfa rara; ";
    if (m.blend.mode > 1) que += "mezcla rara; ";
    return h::pixels(m.blend.mode == 1 ? h::Blend{factor(m.blend.source, true), factor(m.blend.destination, false)} : h::Opaque, h::NoDepth, native::Cull::None, prueba);
}
wc::Stage etapa(std::array<Byte, 4> c, std::array<Byte, 4> a) { wc::Stage s; s.color = c, s.alpha = a, s.colorClamp = s.alphaClamp = 1; return s; }
void pon(wc::Material& m, const wc::Stage& s, Byte mapa, bool vertice, Byte kc = 0, Byte ka = 0) {
    m.stages.push_back(s); m.orders.push_back({mapa, mapa, Byte(vertice ? 4 : 0xFF)}); m.swaps.push_back({}); m.konstColor.push_back(kc); m.konstAlpha.push_back(ka);
}
struct Material { // Lo que hay detrás de los colores, en los trozos del archivo
    uint32_t bits; const Byte *mapas, *giros, *coord, *etapas, *alfa, *mezcla; unsigned nMapas, nGiros, nCoord, nEtapas, nIndirectas;
    explicit Material(const Byte* m) : bits(W(m + 0x3C)) {
        const Byte* k = m + 0x40; nMapas = bits & 15, nGiros = bits >> 4 & 15, nCoord = bits >> 8 & 15, nIndirectas = bits >> 15 & 7, nEtapas = bits >> 18 & 31;
        mapas = k, k += 4 * nMapas; giros = k, k += 20 * nGiros; coord = k, k += 4 * nCoord; k += 4 * (bits >> 25 & 1) + 4 * (bits >> 27 & 1) + 4 * (bits >> 12 & 1) + 20 * (bits >> 13 & 3) + 4 * nIndirectas;
        etapas = k, k += 16 * nEtapas; alfa = bits >> 23 & 1 ? k : nullptr; k += alfa ? 4 : 0; mezcla = bits >> 24 & 1 ? k : nullptr;
    }
};
// El color de un material como lo prepara nw4r::lyt::Material::SetupGX del juego. Siempre con el color de los vértices al final: la consola lo manda siempre.
wc::Material color(const Material& d) {
    wc::Material m; for (auto& t : m.swapTable) t = {0, 1, 2, 3};
    for (auto& c : m.channel) c = {0, 1, 0, 0, 0, 0};
    m.alphaTest = {7, 0, 0, 7, 0}; m.blend = {1, 4, 5, 0};
    if (d.alfa) m.alphaTest = {Byte(d.alfa[0] & 15), d.alfa[2], d.alfa[1], Byte(d.alfa[0] >> 4), d.alfa[3]};
    if (d.mezcla) m.blend = {d.mezcla[0], d.mezcla[1], d.mezcla[2], d.mezcla[3]};
    enum { Cprev, Aprev, C0, A0, C1, A1, C2, A2, Texc, Texa, Rasc, Rasa, Uno, Medio, Konst, Cero }; enum { Pa, a0, a1, a2, Ta, Ra, Ka, Za };
    if (d.nEtapas) {
        for (unsigned i = 0; i < d.nEtapas; ++i) {
            const Byte* e = d.etapas + 16 * i; wc::Stage s; const auto mitad = [](const Byte* p, std::array<Byte, 4>& en, Byte& op, Byte& bias, Byte& escala, Byte& tope, Byte& a, Byte& k) {
                en = {Byte(p[0] & 15), Byte(p[0] >> 4), Byte(p[1] & 15), Byte(p[1] >> 4)}; op = p[2] & 15, bias = p[2] >> 4 & 3, escala = p[2] >> 6; tope = p[3] & 1, a = p[3] >> 1 & 3, k = p[3] >> 3; };
            Byte kc, ka; mitad(e + 4, s.color, s.colorOp, s.colorBias, s.colorScale, s.colorClamp, s.colorOut, kc); mitad(e + 8, s.alpha, s.alphaOp, s.alphaBias, s.alphaScale, s.alphaClamp, s.alphaOut, ka);
            m.stages.push_back(s); m.orders.push_back({e[0], e[3] & 1 ? Byte(0xFF) : e[2], e[1]}); m.swaps.push_back({Byte(e[3] >> 1 & 3), Byte(e[3] >> 3 & 3)}); m.konstColor.push_back(kc); m.konstAlpha.push_back(ka);
        }
        return m;
    }
    if (!d.nMapas) { pon(m, etapa({Cero, C1, Rasc, Cero}, {Za, a1, Ra, Za}), 0xFF, true); return m; }
    constexpr Byte cual[8]{0x1F, 0x1B, 0x17, 0x13, 0x1E, 0x1A, 0x16, 0x12}; // K3 alfa, azul, verde, rojo; K2 igual
    if (d.nMapas == 1) pon(m, etapa({C0, C1, Texc, Cero}, {a0, a1, Ta, Za}), 0, false);
    else {
        if (d.nMapas == 2) { pon(m, etapa({Cero, Cero, Cero, Texc}, {Za, Za, Za, Ta}), 0, false); pon(m, etapa({Texc, Cprev, Konst, Cero}, {Ta, Pa, Ka, Za}), 1, false, cual[0], cual[0]); }
        else for (unsigned i = 0; i < d.nMapas; ++i) pon(m, etapa({Cero, Texc, Konst, Byte(i ? Cprev : Cero)}, {Za, Ta, Ka, Byte(i ? Pa : Za)}), Byte(i), false, cual[i & 7], cual[i & 7]);
        pon(m, etapa({C0, C1, Cprev, Cero}, {a0, a1, Pa, Za}), 0xFF, false);
    }
    pon(m, etapa({Cero, Cprev, Rasc, Cero}, {Za, Pa, Ra, Za}), 0xFF, true);
    return m;
}
std::uint8_t lee(const native::Look& l) { // Qué colores del material lee
    std::uint8_t r = 0; const auto p = [&](Byte v) { if (v >= native::P_Color && v < native::P_Konst) r |= Byte(1 << (v - native::P_Color) / 4); else if (v >= native::P_Konst && v < native::P_Fog) r |= Byte(8 << (v - native::P_Konst) / 4); else if (v >= native::P_Sum) r |= Byte(1 << (v - native::P_Sum) / 4); };
    for (unsigned i = 0; i < l.stageCount; ++i) for (const Byte v : l.stage[i].constant) p(v);
    for (unsigned c = 0; c < 4; ++c) p(l.low[c]), p(l.high[c]), p(l.bufferColor[c]);
    for (unsigned i = 0; i < l.derivedCount; ++i) p(l.derived[i].a), p(l.derived[i].b), p(l.derived[i].c), p(l.derived[i].d);
    return r;
}
// Con alfa 0 en los vértices, ¿no queda nada? Lo que se ha apagado del todo no hace falta ni mandarlo.
bool seApaga(const wc::Program& p, const native::Look& l) {
    std::mt19937 azar(5);
    for (int n = 0; n < 64; ++n) {
        wc::Colors c; wc::Sample s; for (auto& r : c.reg) for (auto& v : r) v = std::int16_t(azar() & 255);
        for (auto& k : c.konst) for (auto& v : k) v = Byte(azar());
        for (auto& i : s.image) for (auto& v : i) v = Byte(azar());
        for (unsigned i = 0; i < 3; ++i) s.raster[i] = Byte(azar());
        if (wc::picaColor(p, l, c, s)[3] > 0) return false;
    }
    return true;
}
struct Mirado { wc::CompiledLook a; double error; bool apaga; };
const Mirado& aspecto(const wc::Program& p) { // Los mismos se repiten por todas las pantallas
    static std::map<std::string, Mirado> hechos; const auto [i, nuevo] = hechos.try_emplace(p.key());
    if (nuevo) { i->second.a = wc::compileLook(p); const bool hay = i->second.a.look.stageCount; i->second.error = hay ? wc::lookError(p, i->second.a.look, 400) : 0; i->second.apaga = hay && seApaga(p, i->second.a.look); }
    return i->second;
}

// ---- Imágenes ----

struct Uso { float x, y, guarda; Byte bordeS, bordeT; }; // Píxeles de la pantalla por cada texel del disco, cuántos texels se guardan por píxel, y qué hace en los bordes (0 sigue, 1 repite, 2 espejo)
struct Lienzo { int w{}, h{}; std::vector<std::array<float, 8>> t; }; // Color por su alfa, alfa, color sin más, 0
double nucleo(double x, double a) { x = std::abs(x); return x < 1 ? ((a + 2) * x - (a + 3)) * x * x + 1 : x < 2 ? a * (((x - 5) * x + 8) * x - 4) : 0; } // Cúbica: con a = -0.5, Catmull-Rom; más allá, aviva los bordes
int borde(int i, int n, Byte b) { if (!b) return std::clamp(i, 0, n - 1); const int m = b == 2 ? 2 * n : n; i = (i % m + m) % m; return i < n ? i : 2 * n - 1 - i; }
// Una dirección a otro tamaño. Lo que la pantalla no puede enseñar (menos de un píxel) se quita aquí, con un filtro bueno: en la consola saldría a saltos.
std::vector<std::vector<std::pair<int, float>>> pesos(int n, int N, double porTexel, Byte b, double viva, double desde = 0, double paso = 0) {
    std::vector<std::vector<std::pair<int, float>>> r(static_cast<std::size_t>(N)); if (paso == 0) paso = double(n) / N;
    const double s = std::max({1.0, std::min(paso, 1 / porTexel), 1 / porTexel});
    for (int i = 0; i < N; ++i) {
        const double u = desde + (i + 0.5) * paso - 0.5; double suma = 0; std::vector<std::pair<int, double>> v;
        for (int k = int(std::ceil(u - 2 * s)); k <= int(std::floor(u + 2 * s)); ++k) { const double p = nucleo((k - u) / s, viva); if (p) v.push_back({borde(k, n, b), p}), suma += p; }
        for (const auto& [k, p] : v) r[std::size_t(i)].push_back({k, float(p / suma)});
    }
    return r;
}
Lienzo cambia(const Lienzo& a, const std::vector<std::vector<std::pair<int, float>>>& x, const std::vector<std::vector<std::pair<int, float>>>& y) {
    Lienzo m{int(x.size()), a.h, {}}, r{int(x.size()), int(y.size()), {}}; m.t.resize(std::size_t(m.w) * std::size_t(m.h)); r.t.resize(std::size_t(r.w) * std::size_t(r.h));
    for (int j = 0; j < m.h; ++j) for (int i = 0; i < m.w; ++i) for (const auto& [k, p] : x[std::size_t(i)]) for (int c = 0; c < 8; ++c) m.t[std::size_t(j * m.w + i)][std::size_t(c)] += p * a.t[std::size_t(j * a.w + k)][std::size_t(c)];
    for (int j = 0; j < r.h; ++j) for (int i = 0; i < r.w; ++i) for (const auto& [k, p] : y[std::size_t(j)]) for (int c = 0; c < 8; ++c) r.t[std::size_t(j * r.w + i)][std::size_t(c)] += p * m.t[std::size_t(k * m.w + i)][std::size_t(c)];
    return r;
}
Lienzo lienzo(const wc::Pixels& p) {
    Lienzo l{p.width, p.height, {}}; l.t.reserve(p.at.size());
    for (const auto& c : p.at) { const float a = float(c.a) / 255; l.t.push_back({float(c.r) * a, float(c.g) * a, float(c.b) * a, float(c.a), float(c.r), float(c.g), float(c.b), 0}); }
    return l;
}
wc::Pixels vuelve(const Lienzo& l) {
    wc::Pixels p; p.width = uint16_t(l.w), p.height = uint16_t(l.h); const auto b = [](float v) { return Byte(std::clamp(v + 0.5f, 0.f, 255.f)); };
    for (const auto& t : l.t) { const float a = std::clamp(t[3], 0.f, 255.f); if (a >= 1) p.at.push_back({b(t[0] * 255 / a), b(t[1] * 255 / a), b(t[2] * 255 / a), b(a)}); else p.at.push_back({b(t[4]), b(t[5]), b(t[6]), b(a)}); }
    return p;
}
unsigned cuantos(unsigned v, unsigned bits) { const unsigned tope = (1u << bits) - 1; return (v * tope + 127) / 255; }
// Cuadros de 8 x 8 desde la fila de abajo, y dentro de cada uno el orden plegado de la PICA.
void escribe(std::vector<Byte>& a, const wc::Pixels& p, PixelFormat f) {
    const auto en = [&](unsigned x, unsigned fila) -> const wc::Color8& { return p.at[std::size_t(p.height - 1u - fila) * p.width + x]; };
    std::size_t n = a.size(); a.resize(n + std::size_t(p.width) * p.height * native::bitsPerPixel(f) / 8);
    for (unsigned ty = 0; ty < p.height; ty += 8) for (unsigned tx = 0; tx < p.width; tx += 8) {
        if (f == PixelFormat::ETC1 || f == PixelFormat::ETC1A4) {
            for (unsigned k = 0; k < 4; ++k) {
                wc::Color8 bloque[16]; Byte peso[16]; std::uint64_t alfa = 0; bool hay = false; const auto pon8 = [&](std::uint64_t v) { for (int b = 0; b < 8; ++b) a[n++] = Byte(v >> 8 * b); };
                for (unsigned i = 0; i < 16; ++i) { bloque[i] = en(tx + 4 * (k & 1) + (i & 3), ty + 4 * (k >> 1) + (i >> 2)); peso[i] = f == PixelFormat::ETC1 || bloque[i].a; hay |= peso[i] != 0; alfa |= std::uint64_t(cuantos(bloque[i].a, 4)) << 4 * (4 * (i & 3) + (i >> 2)); }
                if (!hay) std::fill(peso, peso + 16, Byte(1));
                if (f == PixelFormat::ETC1A4) pon8(alfa);
                pon8(wc::encodeEtc1(bloque, peso));
            }
            continue;
        }
        for (unsigned i = 0; i < 64; ++i) {
            const unsigned x = (i & 1) | (i >> 1 & 2) | (i >> 2 & 4), y = (i >> 1 & 1) | (i >> 2 & 2) | (i >> 3 & 4); const wc::Color8& c = en(tx + x, ty + y); const auto dos = [&](unsigned v) { a[n++] = Byte(v), a[n++] = Byte(v >> 8); };
            switch (f) {
            case PixelFormat::RGBA8: a[n++] = c.a, a[n++] = c.b, a[n++] = c.g, a[n++] = c.r; break;
            case PixelFormat::RGB565: dos(cuantos(c.r, 5) << 11 | cuantos(c.g, 6) << 5 | cuantos(c.b, 5)); break;
            case PixelFormat::RGBA4: dos(cuantos(c.r, 4) << 12 | cuantos(c.g, 4) << 8 | cuantos(c.b, 4) << 4 | cuantos(c.a, 4)); break;
            case PixelFormat::LA8: a[n++] = c.a, a[n++] = c.r; break;
            case PixelFormat::LA4: a[n++] = Byte(cuantos(c.r, 4) << 4 | cuantos(c.a, 4)); break;
            case PixelFormat::L8: a[n++] = c.r; break;
            case PixelFormat::L4: if (i & 1) a[n++] |= Byte(cuantos(c.r, 4) << 4); else a[n] = Byte(cuantos(c.r, 4)); break;
            default: throw wc::FormatError("formato sin escribir");
            }
        }
    }
}
// I4 e I8 valen lo mismo de alfa que de gris: así lee el motor un L4 y un L8. Los demás grises llevan su alfa aparte.
PixelFormat formato(unsigned gx, const wc::Pixels& p, bool fina = false) {
    const std::size_t n = p.at.size(); bool opaca = true, gris = true; for (const auto& c : p.at) opaca &= c.a == 255, gris &= c.r == c.g && c.g == c.b;
    if (gx <= 1) return n > 256 * 256 && gx == 0 ? PixelFormat::L4 : PixelFormat::L8;
    if (gx <= 3 || gris) return n > 128 * 128 && gx == 2 ? PixelFormat::LA4 : PixelFormat::LA8;
    if (opaca) return n > 256 * 256 ? PixelFormat::ETC1 : PixelFormat::RGB565;
    return n > 256 * 256 ? PixelFormat::ETC1A4 : fina && n > 32 * 32 ? PixelFormat::RGBA4 : PixelFormat::RGBA8;
}
// A 4 bits por canal, lo que falta o sobra en un texel pasa a los de al lado (Floyd y Steinberg), pero no a los que no se ven.
void reparte(wc::Pixels& p) {
    const int w = p.width, h = p.height; std::vector<std::array<float, 4>> e(std::size_t(w) * std::size_t(h));
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        auto& c = p.at[std::size_t(y * w + x)]; Byte* v[4] = {&c.r, &c.g, &c.b, &c.a};
        for (unsigned k = 0; k < 4; ++k) {
            const float quiere = float(*v[k]) + (*v[k] && *v[k] < 255 ? e[std::size_t(y * w + x)][k] : 0); const Byte sale = Byte(std::clamp(std::lround(quiere / 17), 0l, 15l) * 17); *v[k] = sale;
            const float sobra = std::clamp(quiere - float(sale), -9.f, 9.f); const auto da = [&](int dx, int dy, float q) { if (x + dx >= 0 && x + dx < w && y + dy < h) e[std::size_t((y + dy) * w + x + dx)][k] += sobra * q; };
            da(1, 0, 7 / 16.f), da(-1, 1, 3 / 16.f), da(0, 1, 5 / 16.f), da(1, 1, 1 / 16.f);
        }
    }
}
native::Image cabecera(PixelFormat f, unsigned w, unsigned hh, unsigned W, unsigned HH) {
    native::Image i{}; i.format = f; i.alpha = f == PixelFormat::RGB565 || f == PixelFormat::ETC1 ? 0 : 2; i.width = uint16_t(w), i.height = uint16_t(hh); i.widthLog2 = Byte(std::countr_zero(W)), i.heightLog2 = Byte(std::countr_zero(HH));
    i.flags = native::ImageWholeS | native::ImageWholeT; i.dataSize = W * HH * native::bitsPerPixel(f) / 8; i.reserved1 = kImagen; i.minFilter = i.magFilter = 1; i.levels = 1; return i;
}
unsigned lado(unsigned n, float porTexel) { return std::clamp(std::bit_ceil(unsigned(std::ceil(float(n) * std::min(porTexel, 1.f) - 0.01f))), 8u, 1024u); } // Ni un píxel de la pantalla sin su texel
wc::Pixels aMedida(const wc::Pixels& p, const Uso& u) {
    const unsigned w = lado(p.width, u.x * u.guarda), hh = lado(p.height, u.y * u.guarda); const double viva = -0.75; // la PICA la suaviza al pintarla: sale compensada
    return vuelve(cambia(lienzo(p), pesos(p.width, int(w), std::min(u.x, 1.f), u.bordeS, viva), pesos(p.height, int(hh), std::min(u.y, 1.f), u.bordeT, viva)));
}
wc::Image delDisco(const Byte* d, std::size_t resto, unsigned f, unsigned w, unsigned hh, const Byte* pal, unsigned fp, unsigned np) {
    wc::Image i; i.format = Byte(f), i.width = uint16_t(w), i.height = uint16_t(hh); const std::size_t t = wc::levelBytes(Byte(f), i.width, i.height); if (t > resto) throw wc::FormatError("imagen cortada");
    i.pixels.assign(d, d + t); if (pal) i.palette.assign(pal, pal + 2 * np), i.paletteFormat = Byte(fp), i.paletteEntries = uint16_t(np); return i;
}
} // namespace
namespace ww::convert { // look_check.cpp las nombra para repasar un disco entero de Wind Waker; aquí solo se usa su cuenta del error
std::string describeProgram(const Material&) { return {}; }
bool isModel(View) { return false; }
Model readModel(View) { return {}; }
void eachFile(const Disc&, const std::function<void(const SourceFile&)>&, unsigned) {}
}

#pragma GCC visibility push(default)
extern "C" {
// Bloque mat1 de un BRLYT -> el del port ("mat2"). El aviso junta lo que no sale exacto.
long lyt_materiales(const Byte* b, long, Byte* a, long cabe, char* aviso, long cabeAviso) try {
    const unsigned n = H(b + 8); Sale s; std::string que; std::map<std::string, uint32_t> hechos; std::vector<std::pair<uint32_t, std::string>> falta; std::vector<Aspecto> aspectos;
    s.w(0x6D617432); s.w(0); s.h(uint16_t(n)); s.h(0); for (unsigned i = 0; i < n; ++i) s.w(0);
    std::map<uint32_t, uint32_t> puestos; // Varios nombres pueden llevar al mismo
    for (unsigned i = 0; i < n; ++i) {
        const uint32_t de = W(b + 12 + 4 * i); if (const auto p = puestos.find(de); p != puestos.end()) { s.pon(12 + 4 * i, p->second); continue; }
        const Byte* m = b + de; const Material d(m); const uint32_t en = s.n(); s.pon(12 + 4 * i, en); puestos[de] = en;
        const wc::Material c = color(d); const wc::Program p = wc::programOf(c); const Mirado& v = aspecto(p); Aspecto t{}; t.look = v.a.look; t.pixel = pixeles(c, que); t.colores = Byte(lee(t.look) | (v.apaga && c.blend.mode == 1 && c.blend.source == 4 && (c.blend.destination == 5 || c.blend.destination == 1) ? kSeApaga : 0));
        const std::string nombre(reinterpret_cast<const char*>(m), strnlen(reinterpret_cast<const char*>(m), 20));
        if (!v.a.problem.empty()) que += nombre + ": " + v.a.problem + "; "; else if (v.error > 1.5) { char x[64]; std::snprintf(x, sizeof x, ": error %.1f de 255; ", v.error); que += nombre + x; }
        t.movido = kSinMover; bool primera = true;
        for (unsigned u = 0; u < 3; ++u) {
            auto& k = t.look.coordinate[u]; if (t.look.unit[u] >= native::U_FogRamp) continue;
            Byte giro = kSinMover; const unsigned cual = k.source; if (cual < d.nCoord) { const Byte* g = d.coord + 4 * cual; if (g[1] != 4) que += nombre + ": coordenadas raras; "; if (g[2] != 60 && g[2] >= 30) giro = Byte((g[2] - 30) / 3); }
            if (giro != kSinMover && giro >= d.nGiros) giro = kSinMover;
            k = {native::Generator::Texture0, giro, 0, Byte(cual)}; t.movido = primera || t.movido == giro ? giro : kCadaUna; primera = false;
        }
        s.crudo(m, 20); for (unsigned k = 0; k < 12; ++k) s.h(H(m + 0x14 + 2 * k)); s.crudo(m + 0x2C, 16); s.w(d.nMapas | d.nGiros << 4);
        const std::string clave(reinterpret_cast<const char*>(&t), sizeof t); const auto [k, nuevo] = hechos.try_emplace(clave, uint32_t(aspectos.size())); if (nuevo) aspectos.push_back(t);
        falta.push_back({en, clave}); s.w(k->second);
        for (unsigned j = 0; j < d.nMapas; ++j) s.h(H(d.mapas + 4 * j)), s.crudo(d.mapas + 4 * j + 2, 2);
        s.ws(d.giros, 5 * d.nGiros);
    }
    const uint32_t desde = s.n(); for (const Aspecto& t : aspectos) s.crudo(&t, sizeof t);
    for (const auto& [en, clave] : falta) s.pon(en + 0x40, desde + hechos[clave] * uint32_t(sizeof(Aspecto)) - en);
    s.pon(4, s.n()); if (cabeAviso) std::snprintf(aviso, std::size_t(cabeAviso), "%s", que.c_str());
    return s.entrega(a, cabe);
} catch (const std::exception& e) { return avisa(aviso, cabeAviso, e.what()); }

// Un TPL entero. usos: uno por imagen.
long lyt_tpl(const Byte* b, long n, const Uso* usos, Byte* a, long cabe, char* aviso, long cabeAviso) try {
    if (n < 12 || W(b) != 0x0020AF30) return avisa(aviso, cabeAviso, "no es un TPL");
    const unsigned cuantas = W(b + 4), tabla = W(b + 8); std::vector<wc::Pixels> px; std::vector<native::Image> im; Sale s; s.w(0x0020AF30), s.w(cuantas), s.w(12);
    for (unsigned i = 0; i < cuantas; ++i) s.w(12 + 8 * cuantas + 36 * i), s.w(0);
    const uint32_t registros = 12 + 44 * cuantas;
    for (unsigned i = 0; i < cuantas; ++i) {
        const Byte *c = b + W(b + tabla + 8 * i), *q = W(b + tabla + 8 * i + 4) ? b + W(b + tabla + 8 * i + 4) : nullptr; const unsigned hh = H(c), w = H(c + 2), f = W(c + 4), d = W(c + 8);
        const wc::Pixels p = wc::decode(delDisco(b + d, std::size_t(n) - d, f, w, hh, q ? b + W(q + 8) : nullptr, q ? W(q + 4) : 0, q ? H(q) : 0)); px.push_back(aMedida(p, usos[i]));
        const PixelFormat como = formato(f, px.back(), usos[i].guarda > 1); if (como == PixelFormat::RGBA4) reparte(px.back());
        im.push_back(cabecera(como, w, hh, px.back().width, px.back().height));
        s.h(uint16_t(hh)), s.h(uint16_t(w)), s.w(f), s.w(registros + 32 * i), s.ws(c + 12, 5), s.crudo(c + 32, 3), s.crudo("", 1);
    }
    std::vector<Byte> datos; uint32_t en = (registros + 32 * cuantas + 127) & ~127u;
    for (unsigned i = 0; i < cuantas; ++i) { im[i].data = std::int32_t(en + datos.size() - (registros + 32 * i)); escribe(datos, px[i], im[i].format); datos.resize((datos.size() + 127) & ~std::size_t(127)); s.crudo(&im[i], 32); }
    s.alinea(128); s.crudo(datos.data(), datos.size()); return s.entrega(a, cabe);
} catch (const std::exception& e) { return avisa(aviso, cabeAviso, e.what()); }

// Las hojas de una fuente a varios tamaños: Hojas[], sus imágenes y los píxeles. `desde`: dónde irá esto en el archivo, para que los píxeles caigan en 128.
// Las fuentes de grises guardan en un solo número el borde (0 a 1/2) y el relleno (1/2 a 1). Encogidas así se mezclarían: aquí se separan primero, el
// relleno al gris y la letra entera, con su borde, al alfa. La consola pinta cada uno con su color.
struct Fuente { uint32_t hoja, hojas, formato, columnas, filas, ancho, alto, celdaX, celdaY, letras; };
long lyt_letras(const Byte* b, const Fuente* f, const float* escalas, int cuantas, uint32_t desde, Byte* a, long cabe, char* aviso, long cabeAviso) try {
    const bool grises = f->formato <= 1; std::vector<Lienzo> hojas;
    for (unsigned i = 0; i < f->hojas; ++i) {
        Lienzo l = lienzo(wc::decode(delDisco(b + i * f->hoja, f->hoja, f->formato, f->ancho, f->alto, nullptr, 0, 0)));
        hojas.push_back(std::move(l));
    }
    const unsigned celdas = f->letras; std::vector<Hojas> h(static_cast<std::size_t>(cuantas)); std::vector<std::vector<Lienzo>> px(h.size()); uint32_t imagenes = 0;
    for (std::size_t t = 0; t < h.size(); ++t) {
        const double e = escalas[t]; Hojas& o = h[t]; o.margen = 1, o.pasoX = uint16_t(std::ceil(f->celdaX * e) + 2), o.pasoY = uint16_t(std::ceil(f->celdaY * e) + 2), o.escala = uint16_t(std::lround(e * 256));
        unsigned mejor = ~0u; // Pocas hojas, aunque ocupen algo más: un texto con todas sus letras en una sale de una vez
        for (unsigned w = 64; w <= 1024; w *= 2) for (unsigned hh = 64; hh <= 1024; hh *= 2) {
            const unsigned c = w / o.pasoX, l = hh / o.pasoY; if (!c || !l) continue;
            const unsigned n = (celdas + c * l - 1) / (c * l), ocupa = n * (w * hh + 24000); if (ocupa < mejor) mejor = ocupa, o.ancho = uint16_t(w), o.alto = uint16_t(hh), o.columnas = uint16_t(c), o.filas = uint16_t(l), o.hojas = n;
        }
        const unsigned caben = o.columnas * o.filas; px[t].resize(o.hojas, Lienzo{o.ancho, o.alto, std::vector<std::array<float, 8>>(std::size_t(o.ancho) * o.alto)}); imagenes += o.hojas;
        for (unsigned c = 0; c < celdas; ++c) { // Cada letra por su cuenta: la de al lado no se le mete en el borde
            const Lienzo& de = hojas[c / (f->columnas * f->filas)]; const unsigned k = c % (f->columnas * f->filas); const int x0 = int(1 + k % f->columnas * (f->celdaX + 1)), y0 = int(1 + k / f->columnas * (f->celdaY + 1));
            const int m = 4; Lienzo una{int(f->celdaX) + 2 * m, int(f->celdaY) + 2 * m, {}}; una.t.resize(std::size_t(una.w * una.h));
            for (int y = 0; y < int(f->celdaY); ++y) for (int x = 0; x < int(f->celdaX); ++x) if (x0 + x < de.w && y0 + y < de.h) {
                auto& en = una.t[std::size_t((y + m) * una.w + x + m)]; en = de.t[std::size_t((y0 + y) * de.w + x0 + x)];
                if (grises) { const float v = 2 * en[4]; en = {}, en[3] = std::min(v, 255.f), en[4] = std::clamp(v - 255, 0.f, 255.f); }
            }
            const Lienzo r = cambia(una, pesos(una.w, o.pasoX, e, 0, -1.4, m - 1 / e, 1 / e), pesos(una.h, o.pasoY, e, 0, -0.75, m - 1 / e, 1 / e)); Lienzo& en = px[t][c / caben]; const unsigned q = c % caben;
            for (int y = 0; y < r.h; ++y) for (int x = 0; x < r.w; ++x) en.t[(q / o.columnas * o.pasoY + unsigned(y)) * o.ancho + q % o.columnas * o.pasoX + unsigned(x)] = r.t[std::size_t(y * r.w + x)];
        }
    }
    Sale s; const uint32_t reg = uint32_t(h.size() * sizeof(Hojas)); std::vector<Byte> datos; std::vector<native::Image> im; const uint32_t pix = ((desde + reg + 32 * imagenes + 127) & ~127u) - desde; uint32_t va = 0;
    for (std::size_t t = 0; t < h.size(); ++t) {
        h[t].imagenes = std::int32_t(reg + 32 * va - t * sizeof(Hojas));
        for (const Lienzo& l : px[t]) {
            wc::Pixels p; if (grises) { p.width = uint16_t(l.w), p.height = uint16_t(l.h); for (const auto& q : l.t) { const Byte A = Byte(std::clamp(q[3] + 0.5f, 0.f, 255.f)), R = std::min(A, Byte(std::clamp(q[4] + 0.5f, 0.f, 255.f))); p.at.push_back({R, R, R, A}); } } else p = vuelve(l);
            native::Image i = cabecera(grises ? PixelFormat::LA4 : PixelFormat::LA8, unsigned(l.w), unsigned(l.h), unsigned(l.w), unsigned(l.h));
            i.data = std::int32_t(pix + datos.size() - (reg + 32 * va)); escribe(datos, p, i.format); datos.resize((datos.size() + 127) & ~std::size_t(127)); im.push_back(i); ++va;
        }
    }
    s.crudo(h.data(), reg); s.crudo(im.data(), 32 * im.size()); s.b.resize(pix); s.crudo(datos.data(), datos.size()); return s.entrega(a, cabe);
} catch (const std::exception& e) { return avisa(aviso, cabeAviso, e.what()); }

// Para mirar en el Mac lo que ha salido: una imagen del port, desde su registro, a RGBA de arriba abajo. Devuelve ancho | alto << 16.
long lyt_mira(const Byte* r, Byte* rgba, long cabe) {
    native::Image i; std::memcpy(&i, r, 32); const Byte* p = r + i.data; const unsigned w = 1u << i.widthLog2, hh = 1u << i.heightLog2; if (long(w) * hh * 4 > cabe) return -1;
    for (unsigned y = 0; y < hh; ++y) for (unsigned x = 0; x < w; ++x) {
        const unsigned k = native::texelIndex(x, hh - 1 - y, w); Byte* o = rgba + 4 * (y * w + x); const auto t = [&](Byte R, Byte G, Byte B, Byte A) { o[0] = R, o[1] = G, o[2] = B, o[3] = A; };
        switch (i.format) {
        case PixelFormat::RGBA8: t(p[4 * k + 3], p[4 * k + 2], p[4 * k + 1], p[4 * k]); break;
        case PixelFormat::RGB565: { const unsigned v = p[2 * k] | p[2 * k + 1] << 8; t(Byte((v >> 11) * 255 / 31), Byte((v >> 5 & 63) * 255 / 63), Byte((v & 31) * 255 / 31), 255); break; }
        case PixelFormat::RGBA4: { const unsigned v = p[2 * k] | p[2 * k + 1] << 8; t(Byte((v >> 12) * 17), Byte((v >> 8 & 15) * 17), Byte((v >> 4 & 15) * 17), Byte((v & 15) * 17)); break; }
        case PixelFormat::LA8: t(p[2 * k + 1], p[2 * k + 1], p[2 * k + 1], p[2 * k]); break;
        case PixelFormat::LA4: t(Byte((p[k] >> 4) * 17), Byte((p[k] >> 4) * 17), Byte((p[k] >> 4) * 17), Byte((p[k] & 15) * 17)); break;
        case PixelFormat::L8: t(p[k], p[k], p[k], p[k]); break;
        case PixelFormat::L4: { const Byte v = Byte((p[k / 2] >> (k & 1 ? 4 : 0) & 15) * 17); t(v, v, v, v); break; }
        default: { // ETC1, con o sin su alfa
            const bool conAlfa = i.format == PixelFormat::ETC1A4; const unsigned fila = hh - 1 - y, bloque = (fila / 8 * (w / 8) + x / 8) * 4 + (fila >> 1 & 2) + (x >> 2 & 1); const Byte* q = p + bloque * (conAlfa ? 16 : 8); std::uint64_t al = ~0ull, v = 0;
            if (conAlfa) std::memcpy(&al, q, 8), q += 8; std::memcpy(&v, q, 8); wc::Color8 c[16]; wc::decodeEtc1(v, c); const auto& e = c[(fila & 3) * 4 + (x & 3)]; t(e.r, e.g, e.b, Byte((al >> 4 * (4 * (x & 3) + (fila & 3)) & 15) * 17));
        } }
    }
    return long(w | hh << 16);
}
}
