// The disc's films (THP) made into the console's: port/cine.hpp says what that is.
//
// A picture of the disc is a JPEG of 608 x 464 pixels, or 416 x 320 for the hints. Here it is unpacked, cut to what the
// port's screen shows, made as small as it is seen there, and packed again: the same waves in blocks of 8 x 8, but with
// one set of codes for the whole film, and with every value weighed: what costs more bits than it is worth goes. The
// sound stays as it is.
#include "../nativo/include/port/cine.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

namespace {

using std::int16_t, std::int32_t, std::uint16_t, std::uint32_t, std::uint8_t;
using port::cine::kOrden;
using Datos = std::vector<uint8_t>;

uint32_t de32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint16_t de16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }

struct Plano {
    int w = 0, h = 0;
    std::vector<float> p;
    void pon(int ancho, int alto) { w = ancho, h = alto, p.assign(std::size_t(w) * h, 0.0f); }
};

// ---- Waves ----
struct Ondas {
    float c[8][8];                                 // c[wave][pixel]
    Ondas() { for (int u = 0; u < 8; ++u) for (int x = 0; x < 8; ++x) c[u][x] = float(std::cos((2 * x + 1) * u * M_PI / 16) * (u ? 0.5 : std::sqrt(0.125))); }
} const onda;
void aPixeles(const float* f, float* p, int paso) {
    float m[64] = {};
    for (int v = 0; v < 8; ++v) for (int u = 0; u < 8; ++u) if (const float k = f[v * 8 + u]; k != 0) for (int x = 0; x < 8; ++x) m[v * 8 + x] += k * onda.c[u][x];
    for (int y = 0; y < 8; ++y) {
        float fila[8] = {};
        for (int v = 0; v < 8; ++v) for (int x = 0; x < 8; ++x) fila[x] += onda.c[v][y] * m[v * 8 + x];
        for (int x = 0; x < 8; ++x) p[y * paso + x] = std::clamp(fila[x] + 128, 0.0f, 255.0f);
    }
}
void aOndas(const float (&p)[64], float (&f)[64]) {
    float m[64];
    for (int y = 0; y < 8; ++y) for (int u = 0; u < 8; ++u) { float s = 0; for (int x = 0; x < 8; ++x) s += (p[y * 8 + x] - 128) * onda.c[u][x]; m[y * 8 + u] = s; }
    for (int v = 0; v < 8; ++v) for (int u = 0; u < 8; ++u) { float s = 0; for (int y = 0; y < 8; ++y) s += m[y * 8 + u] * onda.c[v][y]; f[v * 8 + u] = s; }
}

// ---- A picture of the disc: a JPEG whose bits have no zeros after 0xFF ----
struct Disco {
    struct Tabla { std::vector<uint16_t> de = std::vector<uint16_t>(65536); } tabla[4]; // For each 16 bits: length << 8 | symbol
    float paso[4][64];
    Plano plano[3];

    bool lee(const uint8_t* a, const uint8_t* fin) {
        int w = 0, h = 0, cual[3] = {};
        while (fin - a >= 4) {
            if (*a++ != 0xFF) return false;
            while (*a == 0xFF) ++a;
            const int marca = *a++;
            if (marca == 0xD8) continue;
            const int n = de16(a);
            const uint8_t* p = a + 2;
            a += n;
            if (n < 2 || a > fin) return false;
            if (marca == 0xDB) {
                for (; p < a; p += 65) { if (*p > 3) return false; for (int k = 0; k < 64; ++k) paso[*p][kOrden[k]] = p[1 + k]; }
            } else if (marca == 0xC4) {
                while (p < a) {
                    const int t = (*p & 15) * 2 + (*p >> 4); if (t > 3) return false;
                    const uint8_t *cuantos = p + 1, *s = p + 17;
                    uint32_t codigo = 0;
                    std::fill(tabla[t].de.begin(), tabla[t].de.end(), uint16_t(0));
                    for (int l = 1; l <= 16; ++l) for (int i = 0; i < cuantos[l - 1]; ++i, codigo += 1u << (16 - l)) {
                        if (codigo + (1u << (16 - l)) > 65536) return false;
                        std::fill_n(tabla[t].de.begin() + codigo, 1u << (16 - l), uint16_t(l << 8 | *s)); ++s;
                    }
                    p = s;
                }
            } else if (marca == 0xC0) {
                h = de16(p + 1), w = de16(p + 3);
                if (p[5] != 3 || p[7] != 0x22 || p[10] != 0x11 || p[13] != 0x11 || w % 16 || h % 16) return false;
                for (int i = 0; i < 3; ++i) { cual[i] = p[8 + 3 * i]; if (cual[i] > 3) return false; plano[i].pon(i ? w / 2 : w, i ? h / 2 : h); }
            } else if (marca == 0xDA) {
                if (!w) return false;
                uint8_t de[3]; for (int i = 0; i < 3; ++i) { de[i] = p[2 + 2 * i]; if (de[i] & 0xEE) return false; }
                return bloques(a, fin, w / 16, h / 16, de, cual);
            } else if (marca == 0xDD) { if (de16(p)) return false; } // No restarts
        }
        return false;
    }

private:
    bool bloques(const uint8_t* a, const uint8_t* fin, int columnas, int filas, const uint8_t (&de)[3], const int (&cual)[3]) {
        uint64_t bits = 0; int hay = 0;
        const auto mira = [&] { while (hay <= 48) { bits = bits << 8 | (a < fin ? *a : 0); ++a; hay += 8; } return uint32_t(bits >> (hay - 32)); };
        const auto valor = [&](int n) { if (!n) return 0; const int v = int(mira() >> (32 - n)); hay -= n; return v >> (n - 1) ? v : v - (1 << n) + 1; };
        const auto simbolo = [&](const Tabla& t) { const uint16_t s = t.de[mira() >> 16]; hay -= s >> 8; return s; };
        int antes[3] = {};
        for (int y = 0; y < filas; ++y) for (int x = 0; x < columnas; ++x) for (int b = 0; b < 6; ++b) {
            const int i = b < 4 ? 0 : b - 3;
            float f[64] = {};
            uint16_t s = simbolo(tabla[2 * (de[i] >> 4)]); if (!s) return false;
            antes[i] += valor(s & 15); f[0] = antes[i] * paso[cual[i]][0];
            for (int k = 1; k < 64; ++k) {
                s = simbolo(tabla[2 * (de[i] & 15) + 1]); if (!s) return false;
                const int n = s & 15; k += s >> 4 & 15;
                if (!n) { if ((s & 0xF0) == 0xF0) continue; break; }
                if (k > 63) return false;
                f[kOrden[k]] = valor(n) * paso[cual[i]][kOrden[k]];
            }
            Plano& pl = plano[i];
            const int px = i ? x * 8 : x * 16 + (b & 1) * 8, py = i ? y * 8 : y * 16 + (b >> 1) * 8;
            aPixeles(f, &pl.p[std::size_t(py) * pl.w + px], pl.w);
        }
        return a - hay / 8 <= fin + 8;
    }
};

// ---- Smaller: each pixel from all that lie under it (Lanczos, three waves to each side) ----
struct Reduce {
    int n = 0, m = 0;                              // Values of each sum, results
    std::vector<int> desde; std::vector<float> peso;
    Reduce(double a, double b, int hay, int salen) : m(salen) { // The stretch from a to b becomes that many
        const double paso = (b - a) / salen, ancho = std::max(1.0, paso), radio = 3 * ancho;
        n = int(std::ceil(2 * radio)) + 1;
        for (int i = 0; i < salen; ++i) {
            const double centro = a + (i + 0.5) * paso - 0.5; const int d = int(std::ceil(centro - radio));
            std::vector<double> v(n); double suma = 0;
            for (int k = 0; k < n; ++k) { const double t = std::abs(d + k - centro) / ancho, x = M_PI * t; v[k] = t < 1e-9 ? 1 : t < 3 ? 3 * std::sin(x) * std::sin(x / 3) / (x * x) : 0; suma += v[k]; }
            desde.push_back(d); for (double q : v) peso.push_back(float(q / suma));
        }
        lados = hay;
    }
    int lados;
    int sitio(int i, int k) const { return std::clamp(desde[i] + k, 0, lados - 1); }
};
void reduce(const Plano& de, const Reduce& rx, const Reduce& ry, Plano& a) {
    Plano m; m.pon(rx.m, de.h);
    for (int y = 0; y < de.h; ++y) { const float* f = &de.p[std::size_t(y) * de.w]; for (int i = 0; i < rx.m; ++i) { float s = 0; for (int k = 0; k < rx.n; ++k) s += f[rx.sitio(i, k)] * rx.peso[std::size_t(i) * rx.n + k]; m.p[std::size_t(y) * rx.m + i] = s; } }
    a.pon(rx.m, ry.m);
    for (int i = 0; i < ry.m; ++i) for (int k = 0; k < ry.n; ++k) { const float q = ry.peso[std::size_t(i) * ry.n + k]; const float* f = &m.p[std::size_t(ry.sitio(i, k)) * rx.m]; float* t = &a.p[std::size_t(i) * rx.m]; for (int x = 0; x < rx.m; ++x) t[x] += q * f[x]; }
    for (float& v : a.p) v = std::clamp(v, 0.0f, 255.0f);
}

// ---- Codes: short ones for what is frequent (Huffman, at most 16 bits) ----
struct Hechos {
    uint8_t cuantos[16] = {}, simbolo[256] = {}, largo[256] = {}; uint16_t codigo[256] = {};
    void hazlos(const std::vector<uint64_t>& veces) {  // Every symbol with a number above 0 gets one
        struct Nodo { uint64_t v; int a, b; };
        std::vector<uint64_t> peso = veces;
        for (;;) {
            std::vector<Nodo> nodo; std::vector<int> vivos; std::vector<int> cual;
            for (int s = 0; s < 256; ++s) if (peso[s]) { vivos.push_back(int(nodo.size())); nodo.push_back({peso[s], -1, s}); }
            nodo.push_back({1, -1, 256}); vivos.push_back(int(nodo.size()) - 1); // The code of ones only stays free, as in JPEG
            while (vivos.size() > 1) {
                std::sort(vivos.begin(), vivos.end(), [&](int x, int y) { return nodo[x].v != nodo[y].v ? nodo[x].v > nodo[y].v : nodo[x].b > nodo[y].b; });
                const int x = vivos.back(); vivos.pop_back(); const int y = vivos.back(); vivos.pop_back();
                nodo.push_back({nodo[x].v + nodo[y].v, x, y}); vivos.push_back(int(nodo.size()) - 1);
            }
            std::vector<std::pair<int, int>> pila{{vivos[0], 0}}, hojas; int mayor = 0;
            while (!pila.empty()) { const auto [i, l] = pila.back(); pila.pop_back(); if (nodo[i].a < 0) { hojas.push_back({l, nodo[i].b}); mayor = std::max(mayor, l); } else pila.push_back({nodo[i].a, l + 1}), pila.push_back({nodo[i].b, l + 1}); }
            if (mayor > 16) { for (uint64_t& p : peso) if (p) p = p / 2 + 1; continue; } // Flatter, and once more
            std::sort(hojas.begin(), hojas.end(), [](auto x, auto y) { return x.first != y.first ? x.first < y.first : x.second < y.second; });
            // The free code has to be the very last one: it changes places with the last of the longest
            for (auto& h : hojas) if (h.second == 256) { std::swap(h.second, hojas.back().second); break; }
            std::memset(cuantos, 0, sizeof cuantos), std::memset(largo, 0, sizeof largo);
            uint32_t c = 0; int l = 0, n = 0;
            for (auto [lh, s] : hojas) { c <<= lh - l, l = lh; if (s != 256) { simbolo[n++] = uint8_t(s), largo[s] = uint8_t(l), codigo[s] = uint16_t(c), ++cuantos[l - 1]; } ++c; }
            return;
        }
    }
};
struct Tablas { uint8_t paso[2][64]; Hechos codigos[4]; }; // Steps in the order of the data; codes: first values and waves of brightness, of colour
struct Cuenta { std::vector<uint64_t> v[4]; Cuenta() { for (auto& x : v) x.assign(256, 0); } };

int tamano(int v) { v = std::abs(v); int n = 0; while (v) ++n, v >>= 1; return n; }

struct Bits {
    Datos d; uint64_t b = 0; int n = 0;
    void pon(uint32_t v, int k) { b = b << k | (v & ((1u << k) - 1)); n += k; while (n >= 8) n -= 8, d.push_back(uint8_t(b >> n)); }
    void valor(int v, int k) { if (k) pon(uint32_t(v < 0 ? v + (1 << k) - 1 : v), k); }
    void cierra() { if (n) pon(0xFF, 8 - n); }
};

// A block's 63 waves: which values, so that the error and the bits together are least. x: in steps. One place after the
// other: the best way to have a value there, from each place before it.
constexpr float kPrecio = 0.12f;                   // What a bit may cost, in squares of a step
void elige(const float (&x)[64], const Hechos& c, int (&v)[64]) {
    float mejor[64], nada[64]; int antes[64], pone[64], hay[64], n = 0;
    nada[0] = 0, mejor[0] = 0, hay[n++] = 0;
    for (int k = 1; k < 64; ++k) nada[k] = nada[k - 1] + x[k] * x[k];
    for (int k = 1; k < 64; ++k) {
        const float a = std::abs(x[k]); const int q = int(a + 0.5f);
        if (!q) continue;
        int tope = std::min(q, 1023); mejor[k] = 1e30f;
        for (int intento = 0; tope && intento < 3; ++intento) {
            const int bits = tamano(tope); const float error = (a - tope) * (a - tope);
            for (int i = n; i--;) {
                const int j = hay[i], ceros = k - 1 - j; const int s = (ceros & 15) << 4 | bits;
                const float coste = mejor[j] + nada[k - 1] - nada[j] + error + kPrecio * float((ceros >> 4) * c.largo[0xF0] + c.largo[s] + bits);
                if (coste < mejor[k]) mejor[k] = coste, antes[k] = j, pone[k] = tope;
            }
            tope = intento ? (1 << (bits - 1)) - 1 : tope - 1;
        }
        hay[n++] = k;
    }
    float menor = 1e30f; int fin = 0;
    for (int i = 0; i < n; ++i) { const int k = hay[i]; const float coste = mejor[k] + nada[63] - nada[k] + (k < 63 ? kPrecio * c.largo[0] : 0); if (coste < menor) menor = coste, fin = k; }
    std::memset(v, 0, sizeof v);
    for (int k = fin; k; k = antes[k]) v[k] = x[k] < 0 ? -pone[k] : pone[k];
}

// A whole picture. bits null: only counts; with exactas, the values that lie nearest.
void empaqueta(const Plano (&pl)[3], const Tablas& t, bool exactas, Cuenta* cuenta, Bits* bits) {
    for (int i = 0; i < 3; ++i) {
        const Plano& p = pl[i]; const int c = i ? 1 : 0; int antes = 0;
        for (int by = 0; by < (p.h + 7) / 8; ++by) for (int bx = 0; bx < (p.w + 7) / 8; ++bx) {
            float q[64], f[64], x[64]; int v[64];
            for (int y = 0; y < 8; ++y) for (int z = 0; z < 8; ++z) q[y * 8 + z] = p.p[std::size_t(std::min(by * 8 + y, p.h - 1)) * p.w + std::min(bx * 8 + z, p.w - 1)];
            aOndas(q, f);
            for (int k = 0; k < 64; ++k) x[k] = f[kOrden[k]] / t.paso[c][k];
            if (exactas) for (int k = 1; k < 64; ++k) v[k] = int(std::lround(x[k] * 0.9f)); else elige(x, t.codigos[2 * c + 1], v);
            const int dc = int(std::lround(x[0])), d = dc - antes, nd = tamano(d); antes = dc;
            if (cuenta) ++cuenta->v[2 * c][nd]; else { const Hechos& k = t.codigos[2 * c]; bits->pon(k.codigo[nd], k.largo[nd]); bits->valor(d, nd); }
            int ceros = 0, ultimo = 63; while (ultimo && !v[ultimo]) --ultimo;
            const Hechos& w = t.codigos[2 * c + 1];
            const auto sale = [&](int s, int valor, int n) { if (cuenta) ++cuenta->v[2 * c + 1][s]; else { bits->pon(w.codigo[s], w.largo[s]); bits->valor(valor, n); } };
            for (int k = 1; k <= ultimo; ++k) {
                if (!v[k]) { ++ceros; continue; }
                for (; ceros > 15; ceros -= 16) sale(0xF0, 0, 0);
                const int n = tamano(v[k]); sale(ceros << 4 | n, v[k], n); ceros = 0;
            }
            if (ultimo < 63) sale(0, 0, 0);
        }
    }
    if (bits) bits->cierra();
}

// How coarse each wave may be (N. Robidoux's table, made with comparisons by eye); times the film's own factor.
const uint16_t kPasos[64]{16, 16, 16, 18, 25, 37, 56, 85, 16, 17, 20, 27, 34, 40, 53, 75, 16, 20, 24, 31, 43, 62, 91, 135, 18, 27, 31, 40, 53, 74, 106, 156,
                          25, 34, 43, 53, 69, 94, 131, 189, 37, 40, 62, 74, 94, 124, 169, 238, 56, 53, 91, 106, 131, 169, 226, 311, 85, 75, 135, 156, 189, 238, 311, 418};

struct Pelicula {
    Datos d; std::vector<std::size_t> sitio;       // Where each picture's block starts
    int w = 0, h = 0, partes = 0; bool sonido = false; float porSegundo = 0;
    bool abre(const char* ruta) {
        FILE* f = std::fopen(ruta, "rb"); if (!f) return false;
        std::fseek(f, 0, SEEK_END); d.resize(std::size_t(std::ftell(f)) + 16); std::rewind(f);
        const bool bien = std::fread(d.data(), 1, d.size() - 16, f) == d.size() - 16; std::fclose(f);
        if (!bien || d.size() < 128 || std::memcmp(d.data(), "THP", 4)) return false;
        const uint32_t v = de32(&d[16]); std::memcpy(&porSegundo, &v, 4);
        const uint8_t* c = &d[de32(&d[32])]; partes = int(de32(c));
        if (partes < 1 || partes > 2 || c[4] != 0 || (partes == 2 && c[5] != 1)) return false;
        w = int(de32(c + 20)), h = int(de32(c + 24)), sonido = partes == 2;
        if (sonido && (de32(c + 32) != 2 || de32(c + 36) != 32000)) return false;
        std::size_t a = de32(&d[40]), n = de32(&d[24]);
        for (uint32_t i = 0; i < de32(&d[20]); ++i) { if (a + n > d.size() - 16) return false; sitio.push_back(a); const std::size_t sig = de32(&d[a]); a += n, n = sig; }
        return true;
    }
    const uint8_t* imagen(int i, uint32_t& n) const { const uint8_t* p = &d[sitio[i]]; n = de32(p + 8); return p + 8 + 4 * partes; }
    const uint8_t* voz(int i, uint32_t& n) const { const uint8_t* p = &d[sitio[i]]; n = sonido ? de32(p + 12) : 0; return p + 8 + 4 * partes + de32(p + 8); }
};

std::size_t enFicha(int x, int y) {                // Where the console's picture has a pixel
    static constexpr uint8_t kGira[8]{0, 1, 4, 5, 16, 17, 20, 21};
    y = int(port::cine::kFichaAlto) - 1 - y;
    return (std::size_t(y / 8) * (port::cine::kFichaAncho / 8) + std::size_t(x / 8)) * 64 + kGira[x & 7] + 2 * kGira[y & 7];
}

template <class F> void entre(int n, int hilos, F f) {  // f(number, thread) for each, on several cores
    std::atomic<int> i{0}; std::vector<std::thread> v;
    for (int t = 0; t < hilos; ++t) v.emplace_back([&, t] { for (int k; (k = i++) < n;) f(k, t); });
    for (auto& t : v) t.join();
}

} // namespace

// de: a THP; a: the console's film. factor: how coarse (1: hardly visible, 2: visible). cada: only every so many pictures
// (a trial; nothing is written if a is null). medidas: bytes of all pictures, pictures made, error of the brightness as
// dB x 100, its worst picture's. Returns 0, or what went wrong.
extern "C" __attribute__((visibility("default"))) int cine_convierte(const char* de, const char* a, float factor, int hilos, int cada, int64_t* medidas) {
    using namespace port::cine;
    Pelicula peli;
    if (!peli.abre(de)) return 1;
    // What the port's screen shows of the 608 x 456 the original has: 760 of its 812 units of width. A hint lies in the
    // middle, and keeps its place and size to the pixel.
    const bool entera = peli.w == 608;
    if (!entera && (peli.w != 416 || peli.h != 320)) return 2;
    const int W = entera ? kPantallaAncho : kPistaAncho, H = entera ? kPantallaAlto : kPistaAlto;
    const double cortaX = entera ? 608 * (1 - 760.0 / 812) / 2 : (416 - kPistaAncho * (760.0 / 400) * (608.0 / 812)) / 2, cortaY = entera ? 4 : (320 - kPistaAlto * 456.0 / 240) / 2;
    const Reduce rx[2]{{cortaX, peli.w - cortaX, peli.w, W}, {cortaX / 2, (peli.w - cortaX) / 2, peli.w / 2, W / 2}}, ry[2]{{cortaY, peli.h - cortaY, peli.h, H}, {cortaY / 2, (peli.h - cortaY) / 2, peli.h / 2, H / 2}};
    const int todos = int(peli.sitio.size());

    std::vector<Disco> disco(hilos); std::atomic<int> malos{0};
    const auto saca = [&](int i, int t, Plano (&p)[3]) {
        uint32_t n; const uint8_t* j = peli.imagen(i, n);
        if (!disco[t].lee(j, j + n) || disco[t].plano[0].w != peli.w || disco[t].plano[0].h != peli.h) { ++malos; return false; }
        for (int k = 0; k < 3; ++k) reduce(disco[t].plano[k], rx[k > 0], ry[k > 0], p[k]);
        return true;
    };

    Tablas t;
    for (int c = 0; c < 2; ++c) for (int k = 0; k < 64; ++k) t.paso[c][k] = uint8_t(std::clamp(std::lround(kPasos[kOrden[k]] * factor * (c ? 1.2f : 1.0f) * (k ? 1.0f : 0.6f)), 1l, 255l));
    // The codes, from some of the pictures: first with the nearest values, then twice with the chosen ones.
    const int muestra = std::min(todos, 96);
    std::vector<Plano> m(std::size_t(muestra) * 3);
    entre(muestra, hilos, [&](int i, int h) { Plano p[3]; if (saca(int((i + 0.5) * todos / muestra), h, p)) for (int k = 0; k < 3; ++k) m[i * 3 + k] = p[k]; });
    if (malos) return 3;
    for (int vuelta = 0; vuelta < 3; ++vuelta) {
        std::vector<Cuenta> cu(hilos);
        entre(muestra, hilos, [&](int i, int h) { const Plano p[3]{m[i * 3], m[i * 3 + 1], m[i * 3 + 2]}; empaqueta(p, t, !vuelta, &cu[h], nullptr); });
        for (int k = 0; k < 4; ++k) {
            std::vector<uint64_t> v(256);
            for (const auto& c : cu) for (int s = 0; s < 256; ++s) v[s] += c.v[k][s] * 64;
            for (int s = 0; s < 256; ++s) if (k & 1 ? s == 0 || s == 0xF0 || ((s & 15) && (s & 15) <= 10) : s <= 11) ++v[s]; // Whatever a picture may need
            t.codigos[k].hazlos(v);
        }
    }

    Cabeza c{}; c.marca = kMarca, c.ancho = uint16_t(W), c.alto = uint16_t(H), c.cuadros = uint32_t(todos), c.milesimas = uint32_t(std::lround(peli.porSegundo * 1000));
    std::memcpy(c.paso, t.paso, sizeof c.paso);
    for (int k = 0; k < 4; ++k) std::memcpy(c.codigos[k].cuantos, t.codigos[k].cuantos, 16), std::memcpy(c.codigos[k].simbolo, t.codigos[k].simbolo, 256);
    Descifrador ojo; if (!ojo.empieza(c)) return 7;

    // The pictures, each on its own.
    std::vector<Datos> sale(todos); std::vector<double> error(todos, -1);
    entre(todos, hilos, [&](int i, int h) {
        if (i % cada) return;
        Plano p[3]; if (!saca(i, h, p)) return;
        Bits b; empaqueta(p, t, false, nullptr, &b);
        sale[i] = std::move(b.d);
        // As the console will see it
        Datos vista(kFicha); const std::size_t n = sale[i].size(); sale[i].resize(n + 4);
        if (!ojo.imagen(sale[i].data(), n, vista.data())) ++malos;
        sale[i].resize(n);
        if (i % 8) return;
        double e = 0;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { const double d = p[0].p[std::size_t(y) * W + x] - vista[enFicha(x, y)]; e += d * d; }
        error[i] = e / (W * H);
    });
    if (malos) return 4;
    if (medidas) {
        medidas[0] = medidas[1] = 0; double suma = 0, peor = 0; int n = 0;
        for (int i = 0; i < todos; ++i) { if (!sale[i].empty()) medidas[0] += int64_t(sale[i].size()), ++medidas[1]; if (error[i] >= 0) suma += error[i], peor = std::max(peor, error[i]), ++n; }
        const auto db = [](double e) { return int64_t(1000 * std::log10(65025 / std::max(e, 1e-3))); };
        medidas[2] = db(suma / std::max(n, 1)), medidas[3] = db(peor);
    }
    if (!a) return 0;

    // The file.
    std::vector<uint32_t> tam(todos + 1);
    const auto redondo = [](std::size_t n) { return (n + 31) & ~std::size_t(31); };
    for (int i = 0; i < todos; ++i) {
        uint32_t n; const uint8_t* v = peli.voz(i, n);
        const std::size_t voz = n ? sizeof(Voz) + 2 * de32(v) : 0;
        if (n) c.muestras = std::max(c.muestras, de32(v + 4));
        tam[i] = uint32_t(redondo(sizeof(Bloque) + ((sale[i].size() + 3) & ~std::size_t(3)) + voz));
        c.mayor = std::max(c.mayor, tam[i]);
    }
    c.primero = tam[0];
    FILE* f = std::fopen(a, "wb"); if (!f) return 5;
    bool bien = std::fwrite(&c, sizeof c, 1, f) == 1;
    for (int i = 0; i < todos && bien; ++i) {
        Datos b(tam[i]);
        uint32_t n; const uint8_t* v = peli.voz(i, n);
        Bloque q{tam[i + 1], uint32_t(sale[i].size()), n ? de32(v + 4) : 0, n ? de32(v) : 0};
        std::memcpy(b.data(), &q, sizeof q);
        std::memcpy(b.data() + sizeof q, sale[i].data(), sale[i].size());
        if (n) {
            uint8_t* s = b.data() + sizeof q + ((sale[i].size() + 3) & ~std::size_t(3));
            for (int k = 0; k < 36; ++k) { const uint16_t x = de16(v + 8 + 2 * k); std::memcpy(s + 2 * k, &x, 2); }
            std::memcpy(s + sizeof(Voz), v + 80, 2 * std::size_t(q.voz));
        }
        bien = std::fwrite(b.data(), 1, b.size(), f) == b.size();
    }
    return std::fclose(f) || !bien ? 6 : 0;
}

// A picture of a finished film as the screen shows it, for looking at it: rgb has 400 x 240 x 3 bytes. Returns its width | height << 16, 0 if it cannot be.
extern "C" __attribute__((visibility("default"))) int cine_mira(const char* de, int cuadro, uint8_t* rgb) {
    using namespace port::cine;
    FILE* f = std::fopen(de, "rb"); if (!f) return 0;
    Cabeza c; Descifrador ojo; long sitio = sizeof c; uint32_t n; Bloque q{}; Datos d, v(kFicha);
    bool bien = std::fread(&c, sizeof c, 1, f) == 1 && ojo.empieza(c) && uint32_t(cuadro) < c.cuadros;
    n = c.primero;
    for (int i = 0; bien; ++i, sitio += n, n = q.siguiente) {
        bien = !std::fseek(f, sitio, SEEK_SET) && std::fread(&q, sizeof q, 1, f) == 1;
        if (i == cuadro) break;
    }
    if (bien) d.resize(q.imagen + 4), bien = std::fread(d.data(), 1, q.imagen, f) == q.imagen && ojo.imagen(d.data(), q.imagen, v.data());
    std::fclose(f);
    if (!bien) return 0;
    for (int y = 0; y < c.alto; ++y) for (int x = 0; x < c.ancho; ++x) {
        const float l = v[enFicha(x, y)], b = v[enFicha(c.ancho + x / 2, y / 2)] - 128.0f, r = v[enFicha(c.ancho * 3 / 2 + x / 2, y / 2)] - 128.0f;
        const float s[3]{l + 1.402f * r, l - 0.344136f * b - 0.714136f * r, l + 1.772f * b};
        for (int k = 0; k < 3; ++k) rgb[(y * c.ancho + x) * 3 + k] = uint8_t(std::clamp(s[k] + 0.5f, 0.0f, 255.0f));
    }
    return c.ancho | c.alto << 16;
}
