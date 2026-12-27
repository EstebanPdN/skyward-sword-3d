#include "port/lapiz.hpp"

#include "port/imagen.hpp"
#include "render/hand.hpp"
#include <cstring>

extern "C" {
void swNativo(void); // gpu/cola.h
int GSPGPU_FlushDataCache(const void* p, unsigned long n);
extern unsigned __ctru_linear_heap;
}

namespace port::lapiz {

Plano plano{1, 0, 0, 0, 1, 0};

namespace {

constexpr float kAncho = 400, kAlto = 240;
Lienzo gLienzo = kDelJuego;
float gPorAncho = kAncho / (kDelJuego.derecha - kDelJuego.izquierda), gPorAlto = kAlto / (kDelJuego.arriba - kDelJuego.abajo);
unsigned gPaso;                      // The step and the end of its record after the last quad: as long as both are the
void* gMarca;                        // same, nobody else has moved the eye, the viewport or the scissor
bool gCambia = true;

struct Vista { const native::Image* copia; const void* pixeles; unsigned paso; };
Vista gVistas[128];
// The last step that showed an image of each 64 KB of linear memory (128 MB, the low bits of the step's number).
std::uint16_t gUso[2048];
constexpr unsigned trozo(const void* p, unsigned base) { return (unsigned(reinterpret_cast<std::uintptr_t>(p)) - base) >> 16; }

void mira() {
    if (gMarca == render::mark() && gPaso == render::step() && !gCambia) return;
    const float w = gLienzo.derecha - gLienzo.izquierda, h = gLienzo.arriba - gLienzo.abajo;
    const float p[4][4]{{2 / w, 0, 0, -(gLienzo.derecha + gLienzo.izquierda) / w},
                        {0, 2 / h, 0, -(gLienzo.arriba + gLienzo.abajo) / h},
                        {0, 0, 0, -0.5f}, // In the middle of the depths: nothing is cut off
                        {0, 0, 0, 1}};
    render::viewport(0, 0, kAncho, kAlto);
    render::scissor(0, 0, int(kAncho), int(kAlto));
    render::flat(p);
    gCambia = false;
}

} // namespace

void empieza() { swNativo(); }

void lienzo(const Lienzo& l) {
    if (!std::memcmp(&l, &gLienzo, sizeof l)) return;
    gLienzo = l;
    gPorAncho = kAncho / (l.derecha - l.izquierda), gPorAlto = kAlto / (l.arriba - l.abajo);
    gCambia = true;
}
float porAncho() { return gPorAncho; }
float porAlto() { return gPorAlto; }

const native::Image* imagen(const native::Image& i) {
    const void* const p = imagen::pixeles(i);
    const unsigned paso = render::step();
    Vista& v = gVistas[(unsigned(reinterpret_cast<std::uintptr_t>(p)) >> 7 ^ i.wrapS << 5 ^ i.wrapT << 6 ^ i.picture) % std::size(gVistas)];
    if (v.paso == paso && v.pixeles == p && v.copia && !std::memcmp(v.copia, &i, offsetof(native::Image, data))) return v.copia;
    v = {imagen::guarda(i), p, paso};
    if (p)
        for (unsigned t = trozo(p, __ctru_linear_heap), fin = trozo(static_cast<const std::uint8_t*>(p) + i.dataSize, __ctru_linear_heap); t <= fin && t < std::size(gUso); ++t)
            gUso[t] = std::uint16_t(paso);
    return v.copia;
}

void olvida(const void* p, std::size_t n) {
    if (n < 128) return;             // Less than any image takes
    const unsigned paso = render::step();
    for (unsigned t = trozo(p, __ctru_linear_heap), fin = trozo(static_cast<const std::uint8_t*>(p) + n - 1, __ctru_linear_heap); t <= fin && t < std::size(gUso); ++t)
        if (gUso[t] && std::uint16_t(paso - gUso[t]) < 4) {
            render::waitDrawn(render::lastUse());
            return;
        }
}

void escrita(const void* p, std::size_t n) { GSPGPU_FlushDataCache(p, n); }

render::Vertex* cuadros(const render::Surface* s, unsigned n) {
    mira();
    auto* const v = render::quads(s, render::eye(), n);
    gMarca = render::mark();
    gPaso = render::step();
    return v;
}

void rectangulo(float izquierda, float derecha, float arriba, float abajo, const std::uint8_t* color) {
    using namespace render::hand;
    static constexpr native::Look look = render::hand::look({{keep(Raster), keep(Raster)}});
    static constexpr render::Surface s = surface(look, pixels(Over, NoDepth));
    auto* const v = cuadros(s);
    punto(v[0], izquierda, arriba, 0, 0, color), punto(v[1], derecha, arriba, 0, 0, color);
    punto(v[2], derecha, abajo, 0, 0, color), punto(v[3], izquierda, abajo, 0, 0, color);
}

void pantalla(const std::uint8_t* color) {
    empieza();
    lienzo(kDelJuego);
    sinMatriz();
    rectangulo(kDelJuego.izquierda, kDelJuego.derecha, kDelJuego.arriba, kDelJuego.abajo, color);
}

void retrata() {
    static unsigned paso;
    static void* marca;              // Two may want it one after the other
    empieza();
    if (paso == render::step() && marca == render::mark()) return;
    render::copyPicture(render::Copy::Sharp, 0, 0, kAncho, kAlto, true);
    paso = render::step(), marca = render::mark();
}
void retrato(native::Image& i) { imagen::cuadro(i, render::Copy::Sharp, 608, 456); }
void retrato(const std::uint8_t* color) {
    using namespace render::hand;
    static constexpr native::Look look = render::hand::look({{times(Image0, Raster), keep(Raster)}});
    empieza();
    lienzo(kDelJuego);
    sinMatriz();
    native::Image i;
    retrato(i);
    render::Surface s = surface(look, pixels(Opaque, NoDepth));
    s.image[0] = lapiz::imagen(i);
    const Lienzo& l = kDelJuego;
    auto* const v = cuadros(s);
    punto(v[0], l.izquierda, l.arriba, 0, 0, color), punto(v[1], l.derecha, l.arriba, 1, 0, color);
    punto(v[2], l.derecha, l.abajo, 1, 1, color), punto(v[3], l.izquierda, l.abajo, 0, 1, color);
}

} // namespace port::lapiz
