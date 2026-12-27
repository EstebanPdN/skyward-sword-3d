// Raíles: piezas largas hechas de tramos, con una imagen y la luz de la escena: sus luces y las bolas de luz del juego, por la
// normal, como en el original. La GPU pone la luz; el procesador solo copia las juntas de los trozos que se ven.
#ifndef SW_PORT_RIEL_HPP
#define SW_PORT_RIEL_HPP

#include "port/dibujo.hpp"
#include "port/efecto.hpp"
#include "port/ojo.hpp"

#include "m/m3d/m3d.h"
#include "m/m_vec.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace port {

// La primera bola y la imagen, dos veces, por el color con luz; `dos`: más ese color por la segunda bola. Las bolas no dejan
// una unidad libre para la rampa de la niebla: va en la alfa de los vértices.
constexpr native::Look aspectoDeRiel(bool dos) {
    using namespace efecto::mano;
    native::Look l = look({{times(Raster, Image0), keep(Raster)}, {doubled(times(Before, Image1)), keep(Raster)}});
    if (dos) addStage(l, {timesAdd(Raster, Image2, Before), keep(Raster)}), l = from(l, 2, native::Generator::Normal);
    addStage(l, {mix(Before, Fixed, alphaOf(Raster)), keep(Raster), FogColor});
    l.flags = native::LookLit | native::LookFogInPrimary;
    return from(l, 0, native::Generator::Normal);
}

class Riel {                         // Después de efecto::escena()
public:
    static constexpr int kTramos = 16; // Los de un trozo: se ve o no se ve entero, y lleva las dos luces que más le llegan
    struct Normal { std::int16_t x, y, z, matriz; };
    static Normal normal(const mVec3_c& n, float sentido = 1) {
        const float por = sentido * float(native::kNormalOne);
        return {std::int16_t(n.x * por), std::int16_t(n.y * por), std::int16_t(n.z * por), 0};
    }
    struct Vertice {
        static constexpr std::uint16_t kFlags = native::ShapeNormal | native::ShapeTexture0 | native::ShapeTexture0Float;
        nw4r::math::_VEC3 sitio;
        Normal normal;
        nw4r::math::_VEC2 imagen;
    };
    static_assert(sizeof(Vertice) == 28);

    // ¿Se ve algo de una bola del mundo? `hasta`: a esa distancia ya no.
    bool seVe(const mVec3_c& p, float radio, float hasta = 1e9f) const {
        const float(*v)[4] = efecto::vista().m;
        const float z = efecto::hondo(p);
        if (z < -radio || z > hasta) return false;
        const float x = v[0][0] * p.x + v[0][1] * p.y + v[0][2] * p.z + v[0][3], y = v[1][0] * p.x + v[1][1] * p.y + v[1][2] * p.z + v[1][3];
        const float fuera = std::max(z, 0.f) * mPixel + radio * 1.5f;
        return std::fabs(x) < 200 * fuera && std::fabs(y) < 120 * fuera;
    }
    static const render::Surface* superficie(const native::Image* imagen, bool dos, const mVec3_c& centro, float radio) {
        static constexpr native::Look kUna = aspectoDeRiel(false), kDos = aspectoDeRiel(true);
        render::Surface s = conNiebla(efecto::mano::surface(dos ? kDos : kUna, efecto::mano::pixels(efecto::mano::Opaque, efecto::mano::DepthWritten)));
        nw4r::g3d::AmbLightObj ambiente;
        nw4r::math::VEC3 ojo;
        nw4r::math::VEC3Transform(&ojo, reinterpret_cast<const nw4r::math::MTX34*>(&efecto::vista()), &centro);
        const estado::Luces& l = estado::luces(1, 0, ambiente, &ojo, radio);
        s.channel[0] = std::uint16_t(native::ChannelLit | l.bits[0]), s.channel[1] = 0;
        s.light[0] = l.luz[0], s.light[1] = l.luz[1];
        std::memset(s.colors.material, 255, 4), std::memcpy(s.colors.ambient, &ambiente, 4);
        const Bolas& b = bolas();
        s.image[0] = b.multi, s.image[1] = imagen, s.texture[0] = b.matriz;
        if (dos) s.image[2] = b.suma, s.texture[2] = b.matriz;
        return b.matriz && b.multi ? render::keepSurface(s) : nullptr;
    }
    // Barras de cuatro caras: en cada junta, cuatro esquinas y cuatro normales. `borde` dice qué punto de la imagen lleva cada
    // cara a un lado y al otro, y `porJunta` cuántos hay en cada junta. Todo, desde la primera junta del trozo.
    static void barras(const render::Surface* s, std::initializer_list<const mVec3_c*> esquinas, const mVec3_c* normales, const mVec2_c* imagen, unsigned porJunta, const std::uint8_t (&borde)[4][2], int tramos) {
        static constexpr std::uint8_t kCara[4][2]{{1, 0}, {0, 3}, {3, 2}, {2, 1}};
        const unsigned columnas = 4 * esquinas.size();
        Vertice* v = render::vertices<Vertice>((tramos + 1) * 2 * columnas);
        if (!v) return;
        const Vertice* const primero = v;
        for (int i = 0; i <= tramos; ++i, normales += 4, imagen += porJunta) {
            const Normal n[4]{normal(normales[0]), normal(normales[1]), normal(normales[2]), normal(normales[3])};
            for (const mVec3_c* barra : esquinas)
                for (unsigned f = 0; f < 4; ++f)
                    for (unsigned k = 0; k < 2; ++k) *v++ = vertice(barra[4 * i + kCara[f][k]], n[f], imagen[borde[f][k]]);
        }
        cose(s, primero, columnas, tramos);
    }
    // Una cinta: dos puntos en cada junta, con una normal cada cuatro.
    static void cinta(const render::Surface* s, const mVec3_c* puntos, const mVec3_c* normales, const mVec2_c* imagen, int tramos) {
        Vertice* v = render::vertices<Vertice>((tramos + 1) * 2);
        if (!v) return;
        const Vertice* const primero = v;
        for (int i = 0; i <= tramos; ++i) {
            const Normal n = normal(normales[4 * i]);
            for (unsigned k = 0; k < 2; ++k) *v++ = vertice(puntos[2 * i + k], n, imagen[2 * i + k]);
        }
        cose(s, primero, 1, tramos);
    }
    struct Punta { const mVec3_c &sitio; const mVec2_c &imagen; };
    static void cara(const render::Surface* s, const Normal& n, const Punta& a, const Punta& b, const Punta& c, const Punta& d) {
        Vertice* v = render::quads<Vertice>(s, render::world());
        for (const Punta* p : {&a, &b, &c, &d}) *v++ = vertice(p->sitio, n, p->imagen);
    }

private:
    struct Bolas { const native::Image *multi, *suma; const render::Matrix* matriz; };
    static const Bolas& bolas() {    // Las mismas en todo el paso
        static Bolas b;
        static unsigned paso = ~0u;
        if (paso == render::step()) return b;
        paso = render::step();
        b = {efecto::imagenDeEsfera("LmBGMulti"), efecto::imagenDeEsfera("LmBGAdd"), nullptr};
        if (auto* m = render::keep<nw4r::math::MTX34>()) m3d::getCurrentCamera().GetEnvironmentTexMtx(m), b.matriz = reinterpret_cast<const render::Matrix*>(m);
        return b;
    }
    static Vertice vertice(const mVec3_c& p, const Normal& n, const mVec2_c& imagen) {
        const float(&o)[3] = render::origin();
        return {{p.x - o[0], p.y - o[1], p.z - o[2]}, n, {imagen.x, imagen.y}};
    }
    // Los triángulos de unas juntas que tienen `columnas` parejas de vértices cada una.
    static void cose(const render::Surface* s, const Vertice* v, unsigned columnas, int tramos) {
        static struct { unsigned columnas, paso; const std::uint16_t* indices; } hechos[3];
        static unsigned turno;
        const std::uint16_t* indices = nullptr;
        for (const auto& h : hechos) if (h.columnas == columnas && h.paso == render::step()) indices = h.indices;
        if (!indices) {
            auto* q = render::vertices<std::uint16_t>(kTramos * columnas * 6);
            if (!q) return;
            hechos[turno++ % 3] = {columnas, render::step(), indices = q};
            for (unsigned a = 0; a < kTramos * 2 * columnas; a += 2) {
                const unsigned b = a + 2 * columnas;
                for (unsigned x : {a, a + 1, b + 1, a, b + 1, b}) *q++ = std::uint16_t(x);
            }
        }
        render::batch(s, render::world(), v, indices, tramos * columnas * 6);
    }
    float mPixel = efecto::pixel();
};

} // namespace port

#endif // SW_PORT_RIEL_HPP
