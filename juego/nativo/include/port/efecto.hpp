// Lo que comparten los efectos que el juego dibuja a mano: cuadros que miran al ojo, líneas con grosor y la pantalla entera.
#ifndef SW_PORT_EFECTO_HPP
#define SW_PORT_EFECTO_HPP

#include "render/hand.hpp"
#include "render/render.hpp"

#include "nw4r/math/math_types.h"
#include "rvl/GX/GXTypes.h"

namespace EGG { struct ResTIMG; }

namespace port::efecto {

namespace mano = render::hand;

// Una imagen BTI convertida en el Mac (datos/particulas.py). Nula: no lo está, y lo que la lleva no se dibuja.
const native::Image* imagen(const EGG::ResTIMG* bti);

// ---- Aspectos ----
// Color y alfa de los vértices por los de la imagen; la imagen elige entre el segundo color (negro en ella) y el de los
// vértices (blanco); solo el color de los vértices.
constexpr native::Look kImagen = mano::look({{mano::times(mano::Raster, mano::Image0), mano::times(mano::Raster, mano::Image0)}});
constexpr native::Look kDosColores = mano::look({{mano::mix(mano::Fixed, mano::Raster, mano::Image0), mano::times(mano::Raster, mano::Image0), mano::C1}});
constexpr native::Look kColor = mano::look({{mano::keep(mano::Raster), mano::keep(mano::Raster)}});

constexpr std::uint32_t kAlgo = native::alphaWord(native::Compare::Greater, 0); // Lo que no se ve no gasta mezcla
constexpr mano::Depth kDetras{mano::FartherOrSame, false}; // Solo donde la escena está más cerca
constexpr native::PixelState mezcla(mano::Depth profundidad) { return mano::pixels(mano::Over, profundidad, native::Cull::None, kAlgo); }
constexpr native::PixelState suma(mano::Depth profundidad) { return mano::pixels(mano::Lighter, profundidad, native::Cull::None, kAlgo); }

// `niebla`: el aspecto está hecho con fogged() y lleva la de la escena.
const render::Surface* superficie(const native::Look& look, const native::PixelState& pixel, const native::Image* imagen = nullptr, GXColor segundo = {0, 0, 0, 0}, bool niebla = false);

// ---- Dónde se dibuja ----
// La escena, con la cámara que tenga ahora el juego. Falso: no se vería nada.
bool escena();
const render::Matrix& vista();       // De esa cámara, del mundo al ojo
float pixel();                       // Lo que mide un píxel de la 3DS a distancia 1 del ojo
// La pantalla entera: x e y de 0 a 1 desde arriba a la izquierda.
bool pantalla();

// ---- Qué se dibuja ----
// Un cuadro de lado 1 con esa matriz, que lleva delante del ojo. La imagen, una vez, o `veces`.
void cuadro(const render::Surface* s, const nw4r::math::MTX34& m, GXColor color, float veces = 1);
// Un cuadro del mundo que mira al ojo, girado (65536 es una vuelta). Lo que cae detrás del ojo no se dibuja.
void giro(const render::Surface* s, const nw4r::math::VEC3& sitio, float lado, short angulo, GXColor color);
float hondo(const nw4r::math::VEC3& sitio); // A cuánto está delante del ojo
// La copia de la pantalla no tiene nada por encima ni a la derecha. Quien la mira desplazada hasta ahí (de 0 a 1) se dibuja
// a trozos: pegado a esos dos bordes repite la última fila y la última columna buenas. f(x0, y0, x1, y1, s0, t0, s1, t1).
template <class F> void aTrozos(float derecha, float arriba, F&& f) {
    const float x[3]{0, 1 - derecha, 1}, y[3]{0, arriba, 1};
    for (unsigned j = 0; j < 2; ++j)
        for (unsigned i = 0; i < 2; ++i)
            if (x[i] < x[i + 1] && y[j] < y[j + 1]) f(x[i], y[j], x[i + 1], y[j + 1], x[i], y[1], x[1], y[j + 1]);
}
// Un cuadro que llena la vista a esa distancia del ojo, con la imagen entera: tapa lo que está más allá (o más acá).
// Si la imagen es una copia de la pantalla, lo que se mira desplazada hacia la derecha y hacia arriba.
void plano(const render::Surface* s, float hondo, GXColor color, float derecha = 0, float arriba = 0);
// Una línea del mundo, con el grosor en sextos de píxel del juego. Más fina que un píxel, se ve menos.
void linea(const render::Surface* s, const nw4r::math::VEC3& a, const nw4r::math::VEC3& b, float sextos, GXColor color);
// Una tira de triángulos en el mundo, de `n` vértices: sus sitios se cuentan desde render::origin(), que cambia con la cámara.
render::Vertex* tira(const render::Surface* s, unsigned n);
inline void vertice(render::Vertex& v, const nw4r::math::VEC3& p, float s, float t, GXColor c) {
    const float(&o)[3] = render::origin();
    v.x = p.x - o[0], v.y = p.y - o[1], v.z = p.z - o[2], v.s = s, v.t = t;
    v.color[0] = c.r, v.color[1] = c.g, v.color[2] = c.b, v.color[3] = c.a;
}
// Un rectángulo de la pantalla, después de pantalla().
void rectangulo(const render::Surface* s, GXColor color, float x0 = 0, float y0 = 0, float x1 = 1, float y1 = 1, float s0 = 0, float t0 = 0, float s1 = 1, float t1 = 1);

// ---- La luz ----
// De un conjunto de luces de la escena, en un sitio del mundo con esa normal. El 0 es el de casi todo; los raíles, los troncos y las setas usan el 1.
class Luz {
public:
    explicit Luz(int conjunto = 0);
    GXColor en(const nw4r::math::VEC3& sitio, const nw4r::math::VEC3& normal, GXColor color) const;
    GXColor suma(const nw4r::math::VEC3& sitio, const nw4r::math::VEC3& normal) const; // Solo las luces, sin el ambiente

private:
    void suma(const nw4r::math::VEC3& sitio, const nw4r::math::VEC3& normal, float (&color)[3]) const;
    const render::Light* mLuz[8];    // Todas las del conjunto, no las dos que caben en la PICA
    unsigned mCuantas;
    float mAmbiente[3]{1, 1, 1};
};
// Lo que una de las bolas de luz del juego (EGG::LightTexture) tiene para esa normal del mundo, vista desde escena(). Con
// `cuanto` menor que 1, más cerca de su centro, que es lo que mira a la cámara.
GXColor esfera(const char* nombre, const nw4r::math::VEC3& normal, float cuanto = 1);
// La bola entera, de lado x lado puntos (rojo, verde, azul), la fila de arriba primero. Nula: no la hay.
const unsigned char (*bola(const char* nombre, int& lado))[4];
// La misma como imagen de la PICA, para quien la mira con la normal de cada vértice. Vale durante este paso.
const native::Image* imagenDeEsfera(const char* nombre);

} // namespace port::efecto

#endif // SW_PORT_EFECTO_HPP
