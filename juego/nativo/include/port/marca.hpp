// Las marcas de un corte (setas, gumarm): triángulos de la malla del juego con una imagen proyectada encima.
#ifndef SW_PORT_MARCA_HPP
#define SW_PORT_MARCA_HPP

#include "port/efecto.hpp"

#include "m/m_mtx.h"
#include "nw4r/g3d.h"

namespace port::marca {

struct Malla {
    const mVec3_c *sitios, *normales;
    const u16 *deSitio, *deNormal;   // Tres por triángulo
    const u16 *cuales;               // Dónde empieza en ellos cada uno de los que se marcan
    int cuantos;
};

// La matriz del mundo a la imagen, con las columnas como las quiere una proyección.
inline void matriz(mMtx_c &m, const nw4r::g3d::TexSrt &srt, const mMtx_c &proyeccion) {
    using nw4r::g3d::TexSrt;
    nw4r::g3d::CalcTexMtx(m, true, srt, TexSrt::Flag(TexSrt::FLAG_ANM_EXISTS | TexSrt::FLAG_ROT_ZERO | TexSrt::FLAG_TRANS_ZERO), TexSrt::TEXMATRIXMODE_3DSMAX);
    for (int i = 0; i < 2; ++i) {
        const f32 z = m.m[i][2];
        m.m[i][2] = m.m[i][3], m.m[i][3] = z;
    }
    m.concat(proyeccion);
}

// `alMundo`: de la malla al mundo. `bola`: el mapa de luz que la tiñe, o ninguno.
inline void pinta(const EGG::ResTIMG *textura, const Malla &malla, const mMtx_c &alMundo, const mMtx_c &aImagen, u8 alfa, const char *bola) {
    const native::Image *const imagen = efecto::imagen(textura);
    if (imagen == nullptr || malla.cuantos <= 0 || alfa == 0 || !efecto::escena()) return;
    auto *const v = render::vertices<render::Vertex>(3 * std::size_t(malla.cuantos));
    if (v == nullptr) return;
    const float(&ojo)[3] = render::eyePlace();
    unsigned n = 0;
    for (int i = 0; i < malla.cuantos; ++i) {
        const u16 *const sitio = malla.deSitio + malla.cuales[i], *const normal = malla.deNormal + malla.cuales[i];
        float mira = 0;
        for (int k = 0; k < 3; ++k) {
            mVec3_c p, d, c;
            alMundo.multVec(malla.sitios[sitio[k]], p);
            alMundo.multVecSR(malla.normales[normal[k]], d);
            aImagen.multVec(p, c);
            const float q = c.z > 1e-4f || c.z < -1e-4f ? 1 / c.z : 1;
            const mVec3_c alOjo(ojo[0] - p.x, ojo[1] - p.y, ojo[2] - p.z);
            mira += alOjo.x * d.x + alOjo.y * d.y + alOjo.z * d.z;
            GXColor color = bola != nullptr ? efecto::esfera(bola, d) : GXColor{255, 255, 255, 255};
            color.a = alfa;
            // Algo más cerca que la malla, que la GPU pone en su sitio con otras cuentas
            efecto::vertice(v[n + k], mVec3_c(p.x + alOjo.x * 0.002f, p.y + alOjo.y * 0.002f, p.z + alOjo.z * 0.002f), c.x * q, c.y * q, color);
        }
        if (mira > 0) n += 3;        // Las de espaldas no se ven
    }
    static constexpr native::Look kAspecto = efecto::mano::fogged(efecto::kImagen);
    render::batch(efecto::superficie(kAspecto, efecto::mezcla(efecto::mano::DepthTested), imagen, {0, 0, 0, 0}, true), render::world(), render::Primitive::Triangles, v, n);
}

} // namespace port::marca

#endif // SW_PORT_MARCA_HPP
