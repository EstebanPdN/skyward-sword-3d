#include "texturas.hpp"
#include <3ds.h>
#include <algorithm>
#include <bit>
#include <cstring>
#include <unordered_map>
#include <vector>
extern "C" const unsigned* swPuntos(const void* cual); // include/luces_cpu.inc: as the PICA reads them
namespace sw {
namespace {
using native::PixelFormat;
using u16_ = std::uint16_t;
struct Clave {
    std::uint32_t datos, tam, formato, tlut;
    bool operator==(const Clave&) const = default;
};
struct Mezcla { std::size_t operator()(const Clave& c) const { return c.datos * 2654435761u ^ c.tam * 40503u ^ c.formato * 7919u ^ c.tlut; } };
struct Hecha { native::Image* imagen; std::uint32_t bytes, fuente, usada, muestra, mirada; };
std::unordered_map<Clave, Hecha, Mezcla> gHechas;
struct Resto { void* p; unsigned paso; };
std::vector<Resto> gRestos;
unsigned gPaso, gBytes;

constexpr std::uint8_t kBloqueAncho[16]{8, 8, 8, 4, 4, 4, 4, 0, 8, 8, 4, 0, 0, 0, 8, 0}, kBloqueAlto[16]{8, 4, 4, 4, 4, 4, 4, 0, 8, 4, 4, 0, 0, 0, 8, 0};
constexpr std::uint8_t kBits[16]{4, 8, 8, 16, 16, 16, 32, 0, 4, 8, 16, 0, 0, 0, 4, 0};
std::uint32_t bytesDe(unsigned f, unsigned w, unsigned h) {
    const unsigned bw = kBloqueAncho[f], bh = kBloqueAlto[f];
    return (w + bw - 1) / bw * bw * ((h + bh - 1) / bh * bh) * kBits[f] / 8;
}
inline unsigned dieciseis(const std::uint8_t* p) { return unsigned(p[0]) << 8 | p[1]; } // Pixels stay big-endian on the disc
struct Rgba { std::uint8_t r, g, b, a; };
inline Rgba de565(unsigned v) { const unsigned r = v >> 11, g = v >> 5 & 63, b = v & 31; return {u8(r << 3 | r >> 2), u8(g << 2 | g >> 4), u8(b << 3 | b >> 2), 255}; }
inline Rgba de5a3(unsigned v) {
    if (v & 0x8000) { const unsigned r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31; return {u8(r << 3 | r >> 2), u8(g << 3 | g >> 2), u8(b << 3 | b >> 2), 255}; }
    const unsigned a = v >> 12 & 7; return {u8((v >> 8 & 15) * 17), u8((v >> 4 & 15) * 17), u8((v & 15) * 17), u8(a << 5 | a << 2 | a >> 1)};
}
inline Rgba deIa8(unsigned v) { return {u8(v), u8(v), u8(v), u8(v >> 8)}; }

// One level as plain texels: 4 bytes each, first row on top.
void abre(const Textura& t, unsigned f, const std::uint8_t* p, unsigned w, unsigned h, Rgba* out, unsigned ancho) {
    const unsigned bw = kBloqueAncho[f], bh = kBloqueAlto[f];
    Rgba paleta[256]; const auto* tl = static_cast<const std::uint8_t*>(t.tlut);
    const auto color = [&](unsigned i) -> Rgba {
        if (!tl) return {255, 0, 255, 255};
        const unsigned v = dieciseis(tl + 2 * i);
        return t.tlutFormato == 0 ? deIa8(v) : t.tlutFormato == 1 ? de565(v) : de5a3(v);
    };
    if (f == 8 || f == 9) for (unsigned i = 0; i < (f == 8 ? 16u : 256u); ++i) paleta[i] = i < t.colores || !t.colores ? color(i) : Rgba{};
    const auto pon = [&](unsigned x, unsigned y, Rgba c) { if (x < w && y < h) out[y * ancho + x] = c; };
    for (unsigned by = 0; by < h; by += bh)
        for (unsigned bx = 0; bx < w; bx += bw) {
            switch (f) {
            case 0: for (unsigned i = 0; i < 64; i += 2, ++p) { const u8 a = u8((*p >> 4) * 17), b = u8((*p & 15) * 17); pon(bx + (i & 7), by + i / 8, {a, a, a, a}); pon(bx + (i & 7) + 1, by + i / 8, {b, b, b, b}); } break;
            case 1: for (unsigned i = 0; i < 32; ++i, ++p) pon(bx + (i & 7), by + i / 8, {*p, *p, *p, *p}); break;
            case 2: for (unsigned i = 0; i < 32; ++i, ++p) { const u8 l = u8((*p & 15) * 17); pon(bx + (i & 7), by + i / 8, {l, l, l, u8((*p >> 4) * 17)}); } break;
            case 3: for (unsigned i = 0; i < 16; ++i, p += 2) pon(bx + (i & 3), by + i / 4, deIa8(dieciseis(p))); break;
            case 4: for (unsigned i = 0; i < 16; ++i, p += 2) pon(bx + (i & 3), by + i / 4, de565(dieciseis(p))); break;
            case 5: for (unsigned i = 0; i < 16; ++i, p += 2) pon(bx + (i & 3), by + i / 4, de5a3(dieciseis(p))); break;
            case 6: for (unsigned i = 0; i < 16; ++i) pon(bx + (i & 3), by + i / 4, {p[2 * i + 1], p[2 * i + 32], p[2 * i + 33], p[2 * i]}); p += 64; break;
            case 8: for (unsigned i = 0; i < 64; i += 2, ++p) pon(bx + (i & 7), by + i / 8, paleta[*p >> 4]), pon(bx + (i & 7) + 1, by + i / 8, paleta[*p & 15]); break;
            case 9: for (unsigned i = 0; i < 32; ++i, ++p) pon(bx + (i & 7), by + i / 8, paleta[*p]); break;
            case 10: for (unsigned i = 0; i < 16; ++i, p += 2) pon(bx + (i & 3), by + i / 4, color(dieciseis(p) & 0x3FFF)); break;
            case 14:
                for (unsigned q = 0; q < 4; ++q, p += 8) {
                    const unsigned c0 = dieciseis(p), c1 = dieciseis(p + 2); Rgba c[4]{de565(c0), de565(c1)};
                    const auto entre = [&](unsigned a, unsigned b, unsigned d) { return Rgba{u8((c[0].r * a + c[1].r * b) / d), u8((c[0].g * a + c[1].g * b) / d), u8((c[0].b * a + c[1].b * b) / d), 255}; };
                    if (c0 > c1) c[2] = entre(5, 3, 8), c[3] = entre(3, 5, 8); else c[2] = entre(1, 1, 2), c[3] = c[2], c[3].a = 0;
                    for (unsigned y = 0; y < 4; ++y) for (unsigned x = 0; x < 4; ++x) pon(bx + (q & 1) * 4 + x, by + (q >> 1) * 4 + y, c[p[4 + y] >> (6 - 2 * x) & 3]);
                }
                break;
            }
        }
}
constexpr std::uint8_t kMortonX[64]{0,1,0,1,2,3,2,3,0,1,0,1,2,3,2,3,4,5,4,5,6,7,6,7,4,5,4,5,6,7,6,7,0,1,0,1,2,3,2,3,0,1,0,1,2,3,2,3,4,5,4,5,6,7,6,7,4,5,4,5,6,7,6,7};
constexpr std::uint8_t kMortonY[64]{0,0,1,1,0,0,1,1,2,2,3,3,2,2,3,3,0,0,1,1,0,0,1,1,2,2,3,3,2,2,3,3,4,4,5,5,4,4,5,5,6,6,7,7,6,6,7,7,4,4,5,5,4,4,5,5,6,6,7,7,6,6,7,7};
// Tiles of 8 x 8 from the lowest row up, as the converter on the Mac writes them.
std::uint8_t* cierra(const Rgba* c, unsigned w, unsigned h, PixelFormat f, std::uint8_t* to) {
    for (unsigned ty = 0; ty < h; ty += 8)
        for (unsigned tx = 0; tx < w; tx += 8)
            for (unsigned i = 0; i < 64; ++i) {
                const Rgba& p = c[(h - 1 - ty - kMortonY[i]) * w + tx + kMortonX[i]];
                unsigned v = 0;
                switch (f) {
                case PixelFormat::RGBA8: to[0] = p.a, to[1] = p.b, to[2] = p.g, to[3] = p.r; to += 4; continue;
                case PixelFormat::RGB565: v = unsigned(p.r >> 3) << 11 | unsigned(p.g >> 2) << 5 | p.b >> 3; break;
                case PixelFormat::RGBA5551: v = unsigned(p.r >> 3) << 11 | unsigned(p.g >> 3) << 6 | unsigned(p.b >> 3) << 1 | p.a >> 7; break;
                case PixelFormat::RGBA4: v = unsigned(p.r >> 4) << 12 | unsigned(p.g >> 4) << 8 | (p.b & 0xF0u) | p.a >> 4; break;
                case PixelFormat::LA8: v = unsigned(p.r) << 8 | p.a; break;
                case PixelFormat::L8: *to++ = p.r; continue;
                case PixelFormat::LA4: *to++ = u8((p.r & 0xF0) | p.a >> 4); continue;
                case PixelFormat::L4: if (i & 1) *to++ |= p.r & 0xF0; else *to = p.r >> 4; continue;
                default: continue;
                }
                to[0] = u8(v), to[1] = u8(v >> 8); to += 2;
            }
    return to;
}
std::uint32_t muestra(const void* p, std::uint32_t n) { // Enough to notice that something else lies there now
    const auto* w = static_cast<const std::uint32_t*>(p); n /= 4; const std::uint32_t paso = std::max<std::uint32_t>(1, n / 16);
    std::uint32_t h = n; for (std::uint32_t i = 0; i < n; i += paso) h = std::rotl(h, 5) * 31 + w[i];
    return h;
}
struct Viva { native::Image* im[3]; unsigned turno, paso, lado, version, hecha; const void* cual; }; // Three, since the GPU may still read the one before
std::unordered_map<std::uint32_t, Viva> gVivas;
void quita(std::unordered_map<Clave, Hecha, Mezcla>::iterator i) { gBytes -= i->second.bytes; sueltaLuego(i->second.imagen); gHechas.erase(i); }
}

void sueltaLuego(void* p) { if (p) gRestos.push_back({p, gPaso}); }
void pasoTexturas(unsigned paso) {
    gPaso = paso;
    std::size_t k = 0; for (const Resto& r : gRestos) if (paso - r.paso > 3) linearFree(r.p); else gRestos[k++] = r;
    gRestos.resize(k);
}
unsigned bytesTexturas() { return gBytes; }
void* lineal(std::size_t n) {
    void* p = linearMemAlign(n, 128);
    if (p) return p;
    // What has not been drawn with for longest goes, one after another until there is a hole of this size.
    std::vector<std::pair<std::uint32_t, Clave>> v; for (auto& [c, h] : gHechas) if (gPaso - h.usada > 3) v.push_back({h.usada, c});
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (const auto& [cuando, c] : v) {
        auto it = gHechas.find(c); gBytes -= it->second.bytes; linearFree(it->second.imagen); gHechas.erase(it);
        if ((p = linearMemAlign(n, 128))) return p;
    }
    return sueltaMallas(gPaso) ? linearMemAlign(n, 128) : nullptr;
}
void esfera(const void* datos, unsigned lado, const void* cual, unsigned version) {
    Viva& v = gVivas[std::uint32_t(datos)];
    if (v.lado != lado) { for (auto*& i : v.im) sueltaLuego(i), i = nullptr; v.lado = lado, v.hecha = 0; }
    v.cual = cual, v.version = version;
}
static const native::Image* alDia(Viva& v) {
    if (v.hecha == v.version) return v.im[v.turno];
    const unsigned* puntos = swPuntos(v.cual); if (!puntos) return v.im[v.turno];
    if (v.paso != gPaso) v.turno = (v.turno + 1) % 3, v.paso = gPaso;
    native::Image*& im = v.im[v.turno]; const unsigned bytes = v.lado * v.lado * 4;
    if (!im) {
        im = static_cast<native::Image*>(lineal(128 + bytes)); if (!im) return nullptr;
        std::memset(im, 0, 128); im->format = PixelFormat::RGBA8; im->width = im->height = u16_(v.lado); im->widthLog2 = im->heightLog2 = std::uint8_t(std::countr_zero(v.lado)); im->levels = 1; im->dataSize = bytes; im->data = 128;
    }
    std::memcpy(reinterpret_cast<std::uint8_t*>(im) + 128, puntos, bytes); svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(im), 128 + bytes);
    v.hecha = v.version; return im;
}
void olvidaTexturas(std::uintptr_t de, std::uintptr_t a) {
    for (auto i = gVivas.begin(); i != gVivas.end();) { auto s = std::next(i); if (i->first >= de && i->first < a) { for (auto* m : i->second.im) sueltaLuego(m); gVivas.erase(i); } i = s; }
    for (auto i = gHechas.begin(); i != gHechas.end();) { auto s = std::next(i); if (i->first.datos >= de && i->first.datos < a) quita(i); i = s; }
}

const native::Image* textura(const Textura& t) {
    const unsigned f = t.formato;
    if (!t.datos || f > 14 || !kBits[f]) return nullptr;
    if (f == 6 && !gVivas.empty()) if (const auto v = gVivas.find(std::uint32_t(t.datos)); v != gVivas.end()) if (const auto* i = alDia(v->second)) return i;
    const unsigned w = (t.tam & 1023) + 1, h = (t.tam >> 10 & 1023) + 1;
    const bool indice = f >= 8 && f <= 10;
    const Clave clave{std::uint32_t(t.datos), t.tam, f | unsigned(t.tlutFormato) << 8 | unsigned(t.niveles) << 16, indice ? std::uint32_t(t.tlut) : 0};
    auto it = gHechas.find(clave);
    if (it != gHechas.end()) {
        Hecha& x = it->second; x.usada = gPaso;
        if (x.mirada == gPaso) return x.imagen;
        x.mirada = gPaso;
        if (muestra(t.datos, x.fuente) == x.muestra) return x.imagen;
        quita(it);
    }
    const unsigned W = std::clamp(std::bit_ceil(w), 8u, 1024u), H = std::clamp(std::bit_ceil(h), 8u, 1024u);
    unsigned niveles = 1; while (niveles < t.niveles && (W >> niveles) >= 8 && (H >> niveles) >= 8 && w == W && h == H) ++niveles;
    static std::vector<Rgba> plano; plano.resize(W * H);
    const auto* p = static_cast<const std::uint8_t*>(t.datos);
    native::Image* im = nullptr; std::uint8_t* to = nullptr; PixelFormat pf{}; std::uint32_t bytes = 0, fuente = 0;
    for (unsigned n = 0; n < niveles; ++n) {
        const unsigned lw = std::max(1u, w >> n), lh = std::max(1u, h >> n), LW = W >> n, LH = H >> n;
        abre(t, f, p, lw, lh, plano.data(), LW);
        // The rest of the table repeats the edge.
        for (unsigned y = 0; y < lh && lw < LW; ++y) std::fill_n(&plano[y * LW + lw], LW - lw, plano[y * LW + lw - 1]);
        for (unsigned y = lh; y < LH; ++y) std::memcpy(&plano[y * LW], &plano[(lh - 1) * LW], LW * 4);
        if (!im) {
            const unsigned clase = indice ? (t.tlutFormato == 0 ? 3 : t.tlutFormato == 1 ? 4 : 5) : f;
            bool opaca = true, unbit = true;
            if (clase == 5 || clase == 14) for (const Rgba& c : plano) { opaca &= c.a == 255; unbit &= c.a == 255 || c.a == 0; }
            pf = clase == 0 ? PixelFormat::L4 : clase == 1 ? PixelFormat::L8 : clase == 2 ? PixelFormat::LA4 : clase == 3 ? PixelFormat::LA8 : clase == 4 ? PixelFormat::RGB565 : clase == 6 ? PixelFormat::RGBA8
                 : opaca ? PixelFormat::RGB565 : unbit ? PixelFormat::RGBA5551 : PixelFormat::RGBA4;
            for (unsigned k = 0; k < niveles; ++k) bytes += (W >> k) * (H >> k) * native::bitsPerPixel(pf) / 8;
            im = static_cast<native::Image*>(lineal(128 + bytes)); if (!im) return nullptr;
            std::memset(im, 0, 128); to = reinterpret_cast<std::uint8_t*>(im) + 128;
        }
        to = cierra(plano.data(), LW, LH, pf, to);
        const std::uint32_t b = bytesDe(f, lw, lh); p += b; fuente += b;
    }
    im->format = pf; im->width = u16_(w); im->height = u16_(h); im->widthLog2 = std::uint8_t(std::countr_zero(W)); im->heightLog2 = std::uint8_t(std::countr_zero(H));
    im->levels = std::uint8_t(niveles); im->maxLevel = std::uint8_t((niveles - 1) * 8); im->dataSize = bytes; im->data = 128;
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(im), 128 + bytes);
    gHechas[clave] = {im, 128 + bytes, fuente, gPaso, muestra(t.datos, fuente), gPaso}; gBytes += 128 + bytes;
    return im;
}
}
