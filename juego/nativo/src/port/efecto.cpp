#include "port/efecto.hpp"

#include "egg/gfx/eggLightManager.h"
#include "egg/gfx/eggLightTextureMgr.h"
#include "m/m3d/m3d.h"
#include "nw4r/math/math_triangular.h"
#include "port/dibujo.hpp"
#include "port/imagen.hpp"
#include "port/ojo.hpp"

#include <cmath>
#include <cstring>

extern "C" { void swNativo(void); bool swImagenDe(const GXTexObj* o, void* imagen); }

namespace port::efecto {
namespace {

Ojo gOjo;

void esquina(render::Vertex& v, float x, float y, float z, float s, float t, GXColor c) {
    v.x = x, v.y = y, v.z = z, v.s = s, v.t = t;
    v.color[0] = c.r, v.color[1] = c.g, v.color[2] = c.b, v.color[3] = c.a;
}

struct Punto { float x, y, z; };
Punto alOjo(const nw4r::math::VEC3& p) {
    const float(*m)[4] = gOjo.vista.m;
    return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3], m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
            m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]};
}

} // namespace

const native::Image* imagen(const EGG::ResTIMG* bti) {
    const auto* i = reinterpret_cast<const native::Image*>(bti);
    return i && i->reserved1 == imagen::kMarca ? i : nullptr;
}

const render::Surface* superficie(const native::Look& look, const native::PixelState& pixel, const native::Image* imagen, GXColor segundo, bool niebla) {
    render::Surface s = mano::surface(look, pixel);
    s.image[0] = imagen;
    const std::int16_t c[4]{segundo.r, segundo.g, segundo.b, segundo.a};
    std::memcpy(s.colors.color[1], c, sizeof c);
    return render::keepSurface(niebla ? conNiebla(s) : s);
}

bool escena() {
    ojoDe(gOjo, m3d::getCurrentCamera());
    return mira(gOjo);
}
const render::Matrix& vista() { return gOjo.vista; }
float pixel() { return 2 / (gOjo.proy[1][1] * gOjo.alto); }

bool pantalla() {
    static constexpr float kPlana[4][4]{{2, 0, 0, -1}, {0, -2, 0, 1}, {0, 0, 0, -0.5f}, {0, 0, 0, 1}};
    Ojo o;
    ojoPlano(o, kPlana);
    return mira(o);
}

void cuadro(const render::Surface* s, const nw4r::math::MTX34& m, GXColor c, float veces) {
    render::Vertex* v = render::quads<render::Vertex>(s, render::eye());
    const float ax = m._00 / 2, ay = m._10 / 2, az = m._20 / 2, bx = m._01 / 2, by = m._11 / 2, bz = m._21 / 2;
    esquina(v[0], m._03 - ax + bx, m._13 - ay + by, m._23 - az + bz, 0, 0, c);
    esquina(v[1], m._03 + ax + bx, m._13 + ay + by, m._23 + az + bz, veces, 0, c);
    esquina(v[2], m._03 + ax - bx, m._13 + ay - by, m._23 + az - bz, veces, veces, c);
    esquina(v[3], m._03 - ax - bx, m._13 - ay - by, m._23 - az - bz, 0, veces, c);
}

float hondo(const nw4r::math::VEC3& p) { return -alOjo(p).z; }

void giro(const render::Surface* s, const nw4r::math::VEC3& sitio, float lado, short angulo, GXColor c) {
    const Punto o = alOjo(sitio);
    if (o.z > -1) return;
    float seno = 0, coseno = 1;
    if (angulo) seno = nw4r::math::SinIdx(angulo), coseno = nw4r::math::CosIdx(angulo);
    const float x = coseno * lado / 2, y = seno * lado / 2;
    render::Vertex* v = render::quads<render::Vertex>(s, render::eye());
    esquina(v[0], o.x - x - y, o.y - y + x, o.z, 0, 0, c);
    esquina(v[1], o.x + x - y, o.y + y + x, o.z, 1, 0, c);
    esquina(v[2], o.x + x + y, o.y + y - x, o.z, 1, 1, c);
    esquina(v[3], o.x - x + y, o.y - y - x, o.z, 0, 1, c);
}

void plano(const render::Surface* s, float hondo, GXColor c, float derecha, float arriba) {
    const float(*p)[4] = gOjo.proy;
    aTrozos(derecha, arriba, [&](float x0, float y0, float x1, float y1, float s0, float t0, float s1, float t1) {
        render::Vertex* v = render::quads<render::Vertex>(s, render::eye());
        for (unsigned i = 0; i < 4; ++i) {
            const bool der = i == 1 || i == 2, abajo = i > 1; // x' = (p00 x + p02 z + p03) / hondo
            const float x = 2 * (der ? x1 : x0) - 1, y = 1 - 2 * (abajo ? y1 : y0);
            esquina(v[i], (x * hondo + p[0][2] * hondo - p[0][3]) / p[0][0], (y * hondo + p[1][2] * hondo - p[1][3]) / p[1][1], -hondo, der ? s1 : s0, abajo ? t1 : t0, c);
        }
    });
}

void linea(const render::Surface* s, const nw4r::math::VEC3& desde, const nw4r::math::VEC3& hasta, float sextos, GXColor c) {
    constexpr float kCerca = -1;     // Delante del ojo, donde un píxel todavía mide algo
    Punto a = alOjo(desde), b = alOjo(hasta);
    if (a.z > kCerca && b.z > kCerca) return;
    const auto corta = [](Punto& p, const Punto& q) {
        const float f = (kCerca - q.z) / (p.z - q.z);
        p = {q.x + (p.x - q.x) * f, q.y + (p.y - q.y) * f, kCerca};
    };
    if (a.z > kCerca) corta(a, b);
    if (b.z > kCerca) corta(b, a);
    float dx = b.x / -b.z - a.x / -a.z, dy = b.y / -b.z - a.y / -a.z;
    const float largo = std::sqrt(dx * dx + dy * dy);
    if (largo < 1e-6f) return;
    float ancho = sextos / 6 * (400.f / 608);
    if (ancho < 1) {
        c.a = std::uint8_t(c.a * ancho + 0.5f);
        if (!c.a) return;
        ancho = 1;
    }
    const float medio = ancho / 2 * pixel() / largo;
    dx *= medio, dy *= medio;
    render::Vertex* v = render::quads<render::Vertex>(s, render::eye());
    esquina(v[0], a.x - dy * a.z, a.y + dx * a.z, a.z, 0, 0, c);
    esquina(v[1], b.x - dy * b.z, b.y + dx * b.z, b.z, 0, 1, c);
    esquina(v[2], b.x + dy * b.z, b.y - dx * b.z, b.z, 1, 1, c);
    esquina(v[3], a.x + dy * a.z, a.y - dx * a.z, a.z, 1, 0, c);
}

render::Vertex* tira(const render::Surface* s, unsigned n) {
    if (n < 3) return nullptr;
    auto* v = render::vertices<render::Vertex>(n);
    if (v) render::batch(s, render::world(), render::Primitive::Strip, v, n);
    return v;
}

void rectangulo(const render::Surface* s, GXColor c, float x0, float y0, float x1, float y1, float s0, float t0, float s1, float t1) {
    render::Vertex* v = render::quads<render::Vertex>(s, render::eye());
    esquina(v[0], x0, y0, 0, s0, t0, c);
    esquina(v[1], x1, y0, 0, s1, t0, c);
    esquina(v[2], x1, y1, 0, s1, t1, c);
    esquina(v[3], x0, y1, 0, s0, t1, c);
}

const native::Image* imagenDeEsfera(const char* nombre) {
    const EGG::CpuTexture* t = m3d::getLightMgr(0)->GetTextureMgr()->getTextureByName(nombre);
    auto* i = t ? render::keep<native::Image>() : nullptr;
    GXTexObj o;
    if (i) t->getTexObj(&o);
    return i && swImagenDe(&o, i) ? i : nullptr;
}

Luz::Luz(int conjunto) {
    nw4r::g3d::AmbLightObj ambiente;
    mCuantas = estado::todas(conjunto, ambiente, mLuz);
    mAmbiente[0] = ambiente.r / 255.f, mAmbiente[1] = ambiente.g / 255.f, mAmbiente[2] = ambiente.b / 255.f;
}

void Luz::suma(const nw4r::math::VEC3& p, const nw4r::math::VEC3& n, float (&l)[3]) const {
    for (unsigned i = 0; i < mCuantas; ++i) {
        const render::Light* luz = mLuz[i];
        const float x = luz->place[0] - p.x, y = luz->place[1] - p.y, z = luz->place[2] - p.z, d2 = x * x + y * y + z * z;
        const float d = (x * n.x + y * n.y + z * n.z) / (std::sqrt(d2 * (n.x * n.x + n.y * n.y + n.z * n.z) + 1e-9f) * (1 + luz->fall * d2));
        if (d > 0) for (unsigned k = 0; k < 3; ++k) l[k] += luz->color[k] * d;
    }
}
GXColor Luz::en(const nw4r::math::VEC3& p, const nw4r::math::VEC3& n, GXColor c) const {
    float l[3]{mAmbiente[0], mAmbiente[1], mAmbiente[2]};
    suma(p, n, l);
    const auto por = [](std::uint8_t a, float b) { return std::uint8_t(a * (b < 1 ? b : 1) + 0.5f); };
    return {por(c.r, l[0]), por(c.g, l[1]), por(c.b, l[2]), c.a};
}
GXColor Luz::suma(const nw4r::math::VEC3& p, const nw4r::math::VEC3& n) const {
    float l[3]{};
    suma(p, n, l);
    const auto octeto = [](float b) { return std::uint8_t((b < 1 ? b : 1) * 255 + 0.5f); };
    return {octeto(l[0]), octeto(l[1]), octeto(l[2]), 255};
}

} // namespace port::efecto
