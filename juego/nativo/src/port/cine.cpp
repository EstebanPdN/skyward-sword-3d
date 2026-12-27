// Also built on the Mac, where the converter looks at every film through it.
#include "port/cine.hpp"

#include <cmath>
#include <cstring>

namespace port::cine {
namespace {

using std::int32_t, std::int64_t, std::uint8_t, std::uint32_t;

constexpr unsigned kFraccion = 12;                 // Bits behind the point while a block is worked out
constexpr int32_t kMedio = (128 << kFraccion) + (1 << (kFraccion - 1)); // Half of the brightest, and half a step

// v times a factor under 4
constexpr int32_t factor(double f) { return int32_t(f * (1 << 29)); }
inline int32_t por(int32_t v, int32_t f) { return int32_t(int64_t(v * 8) * f >> 32); }

// One row or column of eight after Arai, Agui and Nakajima, with five multiplications. kPocas: only the first four
// waves are there. Each wave comes times a factor of its own.
template <unsigned kPaso, bool kPocas> inline void ondas(int32_t* v) {
    const int32_t a0 = v[0], a1 = v[kPaso], a2 = v[2 * kPaso], a3 = v[3 * kPaso];
    const int32_t a4 = kPocas ? 0 : v[4 * kPaso], a5 = kPocas ? 0 : v[5 * kPaso], a6 = kPocas ? 0 : v[6 * kPaso], a7 = kPocas ? 0 : v[7 * kPaso];
    const int32_t s = a2 + a6, d = por(a2 - a6, factor(1.4142135623730951)) - s;
    const int32_t e0 = a0 + a4 + s, e3 = a0 + a4 - s, e1 = a0 - a4 + d, e2 = a0 - a4 - d;
    const int32_t z13 = a5 + a3, z10 = a5 - a3, z11 = a1 + a7, z12 = a1 - a7;
    const int32_t o7 = z11 + z13, z5 = por(z10 + z12, factor(1.8477590650225735));
    const int32_t o6 = z5 - por(z10, factor(2.613125929752753)) - o7;
    const int32_t o5 = por(z11 - z13, factor(1.4142135623730951)) - o6;
    const int32_t o4 = por(z12, factor(1.082392200292394)) - z5 + o5;
    v[0] = e0 + o7, v[7 * kPaso] = e0 - o7;
    v[kPaso] = e1 + o6, v[6 * kPaso] = e1 - o6;
    v[2 * kPaso] = e2 + o5, v[5 * kPaso] = e2 - o5;
    v[4 * kPaso] = e3 + o4, v[3 * kPaso] = e3 - o4;
}
constexpr double kEscala[8]{1, 1.3870398453221475, 1.3065629648763766, 1.1758756024193588, 1, 0.7856949583871022, 0.5411961001461971, 0.2758993792829431};

inline uint32_t byte(int32_t v) {
    v >>= kFraccion;
    return uint32_t(v < 0 ? 0 : v > 255 ? 255 : v);
}
// Four rows of four values out of eight, the uppermost first, become a quarter of a tile: 16 texels in the PICA's order,
// which starts at the lowest row.
inline void cuarto(const int32_t* v, uint8_t* p) {
    const auto dos = [](const int32_t* bajo, const int32_t* alto) { return byte(bajo[0]) | byte(bajo[1]) << 8 | byte(alto[0]) << 16 | byte(alto[1]) << 24; };
    const uint32_t w[4]{dos(v + 24, v + 16), dos(v + 26, v + 18), dos(v + 8, v), dos(v + 10, v + 2)};
    std::memcpy(p, w, 16);
}

inline uint32_t ventana(const uint8_t* datos, uint32_t en) { // The next 25 bits or more, from the top
    uint32_t w;
    std::memcpy(&w, datos + (en >> 3), 4);
    return __builtin_bswap32(w) << (en & 7);
}
constexpr int32_t deBits(uint32_t bits, unsigned n) { return int32_t(bits) - (bits >> (n - 1) ? 0 : (1 << n) - 1); }

} // namespace

bool Descifrador::tabla(Tabla& t, const Codigos& c) {
    std::memcpy(t.simbolo, c.simbolo, 256);
    std::memset(t.entrada, 0, sizeof t.entrada);
    unsigned codigo = 0, sitio = 0;
    for (unsigned l = 1; l <= 16; ++l, codigo <<= 1) {
        const unsigned n = c.cuantos[l - 1];
        if (codigo + n > 1u << l || sitio + n > 256) return false;
        t.salto[l] = int32_t(sitio) - int32_t(codigo);
        if (l <= kMira) {
            const unsigned resto = kMira - l;      // Bits of the value that are seen together with the code
            for (unsigned i = 0; i < n; ++i) {
                const unsigned s = c.simbolo[sitio + i], tam = s & 15;
                uint32_t* e = t.entrada + ((codigo + i) << resto);
                const uint32_t ceros = (s >> 4) << 8;
                for (unsigned j = 0; j < 1u << resto; ++j)
                    e[j] = tam > resto ? l | ceros | tam << 12 : (l + tam) | ceros | (tam ? uint32_t(deBits(j >> (resto - tam), tam)) << 16 : 0u);
            }
        }
        sitio += n, codigo += n;
        t.ultimo[l] = n ? int32_t((codigo << (16 - l)) - 1) : -1;
    }
    t.ultimo[17] = 0x10000;
    return true;
}

bool Descifrador::empieza(const Cabeza& c) {
    ancho_ = c.ancho, alto_ = c.alto;
    if (c.marca != kMarca || !ancho_ || !alto_ || ancho_ % 16 || ancho_ * 2 > kFichaAncho || alto_ > kFichaAlto) return false;
    for (unsigned i = 0; i < 4; ++i) if (!tabla(tablas_[i], c.codigos[i])) return false;
    for (unsigned i = 0; i < 2; ++i)
        for (unsigned k = 0; k < 64; ++k) paso_[i][k] = int32_t(std::lround(c.paso[i][k] * kEscala[kOrden[k] / 8] * kEscala[kOrden[k] % 8] / 8 * (1 << kFraccion)));
    return true;
}

// The next value: its zeros in front in bits 8-11, the value in bits 16-31. ~0: no such code.
inline uint32_t Descifrador::valor(Bits& b, const Tabla& t) {
    uint32_t w = ventana(b.datos, b.en);
    const uint32_t e = t.entrada[w >> (32 - kMira)];
    unsigned l = e & 31, tam = e >> 12 & 15;
    if (l && !tam) [[likely]] {
        b.en += l;
        return e;
    }
    uint32_t ceros = e & 0xF00;
    if (!l) {
        const int32_t codigo = int32_t(w >> 16);
        l = kMira + 1;
        while (codigo > t.ultimo[l]) ++l;
        if (l > 16) return ~0u;
        const unsigned s = t.simbolo[uint8_t((codigo >> (16 - l)) + t.salto[l])];
        ceros = (s >> 4) << 8, tam = s & 15;
        b.en += l, l = 0;
        if (!tam) return ceros;
        w = ventana(b.datos, b.en);
    }
    b.en += l + tam;
    return ceros | uint32_t(deBits(w << l >> (32 - tam), tam)) << 16;
}

bool Descifrador::imagen(const uint8_t* datos, std::size_t n, uint8_t* pixeles) const {
    Bits b{datos, 0};
    const uint32_t fin = uint32_t(n) * 8;
    alignas(32) int32_t v[64];
    unsigned izquierda = 0;                        // In tiles
    for (unsigned parte = 0; parte < 3; ++parte) {
        const unsigned columnas = (parte ? ancho_ / 2 : ancho_) / 8, filas = ((parte ? alto_ / 2 : alto_) + 7) / 8;
        const Tabla &primeros = tablas_[parte ? 2 : 0], &demas = tablas_[parte ? 3 : 1];
        const int32_t* const paso = paso_[parte ? 1 : 0];
        int32_t primero = 0;                       // Of the block before
        for (unsigned fila = 0; fila < filas; ++fila) {
            uint8_t* a = pixeles + ((kFichaAlto / 8 - 1 - fila) * (kFichaAncho / 8) + izquierda) * 64;
            for (unsigned columna = 0; columna < columnas; ++columna, a += 64) {
                uint32_t e = valor(b, primeros);
                if (e == ~0u) return false;
                primero += int32_t(e) >> 16;
                unsigned ultimo = 0;
                for (unsigned k = 1; k < 64; ++k) {
                    e = valor(b, demas);
                    const int32_t x = int32_t(e) >> 16;
                    k += e >> 8 & 15;
                    if (!x) {
                        if ((e & 0xF00) == 0xF00) continue; // Sixteen zeros
                        break;                     // The rest is zero
                    }
                    if (k > 63) return false;
                    if (!ultimo) std::memset(v, 0, sizeof v);
                    v[kOrden[k]] = x * paso[k];
                    ultimo = k;
                }
                const int32_t medio = primero * paso[0] + kMedio;
                if (!ultimo) {
                    std::memset(a, int(byte(medio)), 64);
                    continue;
                }
                v[0] = medio;
                if (ultimo < 10) {                 // Only slow waves
                    for (unsigned i = 0; i < 4; ++i) ondas<8, true>(v + i);
                    for (unsigned i = 0; i < 8; ++i) ondas<1, true>(v + 8 * i);
                } else {
                    for (unsigned i = 0; i < 8; ++i) ondas<8, false>(v + i);
                    for (unsigned i = 0; i < 8; ++i) ondas<1, false>(v + 8 * i);
                }
                cuarto(v, a + 32), cuarto(v + 4, a + 48);
                cuarto(v + 32, a), cuarto(v + 36, a + 16);
            }
            if (b.en > fin) return false;
        }
        izquierda += columnas;
    }
    return true;
}

void suena(const Voz& voz, const uint8_t* datos, unsigned bytes, unsigned muestras, std::int16_t* sale) {
    for (unsigned lado = 0; lado < 2; ++lado, datos += bytes) {
        int32_t y1 = voz.antes[lado][0], y2 = voz.antes[lado][1];
        const uint8_t* p = datos;
        for (unsigned i = 0; i < muestras; ++p) {  // Fourteen values in eight bytes; the first one says how to read them
            const std::int16_t* peso = voz.peso[lado][*p >> 4 & 7];
            const unsigned sube = (*p & 15) + 11;
            for (unsigned k = 0; k < 14 && i < muestras; ++k, ++i) {
                if (!(k & 1)) ++p;
                const int32_t x = k & 1 ? int32_t(uint32_t(*p) << 28) >> 28 : int32_t(uint32_t(*p) << 24) >> 28;
                int32_t y = int32_t((int64_t(peso[0]) * y1 + int64_t(peso[1]) * y2 + (int64_t(x) << sube) + 1024) >> 11);
                y = y < -32768 ? -32768 : y > 32767 ? 32767 : y;
                sale[2 * i + lado] = std::int16_t(y), y2 = y1, y1 = y;
            }
        }
    }
}

} // namespace port::cine
