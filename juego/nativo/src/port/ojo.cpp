#include "port/ojo.hpp"

#include "m/m3d/m3d.h"
#include "nw4r/g3d/g3d_camera.h"
#include "nw4r/g3d/g3d_scnroot.h"
#include "rvl/GX.h"

#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" void swNativo(void);

namespace port {

float gAcerca;
bool gAlfa;

namespace {

constexpr float kAncho = 400, kAlto = 240, kPorX = 400.f / 608, kPorY = 240.f / 456; // La imagen del juego mide 608 x 456

// La PICA solo dibuja dentro de su imagen: del visor del juego queda la parte que cae en ella, con la proyección de esa parte.
void visor(Ojo& o, float x, float y, float ancho, float alto, float cerca, float lejos) {
    float(*m)[4] = o.proy;
    const float rango = lejos - cerca;
    if (lejos != 1 || rango != 1)
        for (unsigned k = 0; k < 4; ++k) m[2][k] = m[2][k] * rango + m[3][k] * (lejos - 1);
    x *= kPorX, ancho *= kPorX, y *= kPorY, alto *= kPorY;
    const float x0 = std::max(0.f, x), y0 = std::max(0.f, y), x1 = std::min(kAncho, x + ancho), y1 = std::min(kAlto, y + alto);
    if (x1 - x0 >= 1 && y1 - y0 >= 1 && (x0 != x || y0 != y || x1 != x + ancho || y1 != y + alto)) {
        const float a = ancho / (x1 - x0), b = ((x + ancho / 2) - (x0 + x1) / 2) / ((x1 - x0) / 2);
        const float c = alto / (y1 - y0), d = -((y + alto / 2) - (y0 + y1) / 2) / ((y1 - y0) / 2);
        for (unsigned k = 0; k < 4; ++k) m[0][k] = m[0][k] * a + m[3][k] * b, m[1][k] = m[1][k] * c + m[3][k] * d;
    }
    o.x = x0, o.y = y0, o.ancho = x1 - x0, o.alto = y1 - y0;
}
void tijera(Ojo& o, float x, float y, float ancho, float alto) {
    o.tx = int(std::floor(x * kPorX)), o.ty = int(std::floor(y * kPorY));
    o.tAncho = int(std::ceil((x + ancho) * kPorX)) - o.tx, o.tAlto = int(std::ceil((y + alto) * kPorY)) - o.ty;
}

} // namespace

void ojoDe(Ojo& o, const nw4r::g3d::Camera& camara) {
    nw4r::math::MTX34 vista;
    nw4r::math::MTX44 proy;
    camara.GetCameraMtx(&vista);
    camara.GetProjectionMtx(&proy);
    std::memcpy(&o.vista, &vista, sizeof o.vista);
    std::memcpy(o.proy, &proy, sizeof o.proy);
    o.plano = false;
    float x, y, ancho, alto, cerca, lejos;
    camara.GetViewport(&x, &y, &ancho, &alto, &cerca, &lejos);
    const nw4r::g3d::CameraData& c = camara.ref();
    visor(o, x - float(c.scissorOffsetX), y - float(c.scissorOffsetY), ancho, alto, cerca + gAcerca, lejos + gAcerca);
    tijera(o, float(int(c.scissorX) - c.scissorOffsetX), float(int(c.scissorY) - c.scissorOffsetY), float(c.scissorWidth), float(c.scissorHeight));
}

void ojoPlano(Ojo& o, const float proy[4][4]) {
    o.vista = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
    std::memcpy(o.proy, proy, sizeof o.proy);
    o.plano = true;
    o.x = o.y = 0, o.ancho = kAncho, o.alto = kAlto;
    o.tx = o.ty = 0, o.tAncho = int(kAncho), o.tAlto = int(kAlto);
}

void ojoPlano(Ojo& o) {
    f32 p[GX_PROJECTION_SZ], v[GX_VIEWPORT_SZ];
    GXGetProjectionv(p);
    GXGetViewportv(v);
    float m[4][4]{};
    if (p[0] != 0) m[0][0] = p[1], m[0][3] = p[2], m[1][1] = p[3], m[1][3] = p[4], m[2][2] = p[5], m[2][3] = p[6], m[3][3] = 1;
    else m[0][0] = p[1], m[0][2] = p[2], m[1][1] = p[3], m[1][2] = p[4], m[2][2] = p[5], m[2][3] = p[6], m[3][2] = -1;
    ojoPlano(o, m);
    visor(o, v[0], v[1], v[2], v[3], v[4], v[5]);
}

bool nieblaDe(Niebla& n, unsigned cual) {
    const nw4r::g3d::Fog niebla = m3d::getScnRoot()->GetFog(int(cual));
    if (!niebla.IsValid()) return false;
    const nw4r::g3d::FogData& d = niebla.ref();
    if (d.type == GX_FOG_NONE || d.endz <= d.startz) return false;
    n = {d.startz, d.endz, {d.color.r, d.color.g, d.color.b}};
    return true;
}

bool mira(const Ojo& o, render::Slot hueco) {
    if (o.ancho < 1 || o.alto < 1 || o.tx + o.tAncho <= 0 || o.ty + o.tAlto <= 0 || o.tx >= int(kAncho) || o.ty >= int(kAlto)) return false;
    swNativo();
    render::viewport(o.x, o.y, o.ancho, o.alto);
    render::scissor(o.tx, o.ty, o.tAncho, o.tAlto);
    if (o.plano) render::flat(o.proy);
    else render::camera(hueco, o.vista, o.proy);
    return true;
}

} // namespace port
