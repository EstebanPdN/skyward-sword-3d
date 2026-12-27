// The pen for all that lies flat on the screen: nw4r's layouts, letters, fades. Whoever draws says where the canvas is,
// where the next points lie on it, and asks for quads. Quads of one look that follow each other go out as one draw.
#ifndef PORT_LAPIZ_HPP
#define PORT_LAPIZ_HPP

#include "render/render.hpp"

namespace port::lapiz {

// ---- Where ----

// Before each run of drawings: what the game asked GX for until now is drawn first (gpu/cola.h).
void empieza();

// What part of the canvas fills the screen. The game composes on 608 x 456 around the middle, y upwards, and says itself
// what must not be pulled wide (Pane: location adjust); so its canvas covers our 400 x 240 as it covered a 16:9 picture.
struct Lienzo { float izquierda, derecha, arriba, abajo; };
constexpr Lienzo kDelJuego{-304, 304, 228, -228};
void lienzo(const Lienzo& l);
float porAncho();                    // Pixels of the screen for one unit of the canvas
float porAlto();

// Where the points that follow lie on the canvas. Without depth: the game's projection for them has none.
struct Plano { float xx, xy, x0, yx, yy, y0; };
extern Plano plano;
inline void matriz(const float (*m)[4]) { plano = {m[0][0], m[0][1], m[0][3], m[1][0], m[1][1], m[1][3]}; }
inline void sinMatriz() { plano = {1, 0, 0, 0, 1, 0}; }

// ---- What ----

// An image as it is now, the same record each time through the step: equal pointers let quads join.
const native::Image* imagen(const native::Image& i);
// Memory that is given back: waits until no picture shows an image from it any more.
void olvida(const void* p, std::size_t n);
// Written by the CPU, read by the GPU from now on.
void escrita(const void* p, std::size_t n);

// Room for n quads, corner after corner around each: upper left, upper right, lower right, lower left.
render::Vertex* cuadros(const render::Surface* s, unsigned n = 1); // One that render::keepSurface() gave in this step
inline render::Vertex* cuadros(const render::Surface& s, unsigned n = 1) { return cuadros(render::keepSurface(s), n); }
inline void punto(render::Vertex& v, float x, float y, float s, float t, const std::uint8_t* color) {
    v.x = plano.xx * x + plano.xy * y + plano.x0;
    v.y = plano.yx * x + plano.yy * y + plano.y0;
    v.z = 0;
    v.s = s, v.t = t;
    __builtin_memcpy(v.color, color, 4);
}
// One colour, blended by its alpha.
void rectangulo(float izquierda, float derecha, float arriba, float abajo, const std::uint8_t* color);
void pantalla(const std::uint8_t* color); // The whole screen, whatever was set before: a fade

// ---- The still picture behind a menu ----

void retrata();                      // What has been drawn so far; kept until the next time
void retrato(native::Image& i);      // It as an image. Its coordinates 0 to 1 cover the screen
void retrato(const std::uint8_t* color); // It all over the screen, times a colour

} // namespace port::lapiz

#endif // PORT_LAPIZ_HPP
