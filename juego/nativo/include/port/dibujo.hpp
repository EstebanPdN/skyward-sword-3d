// Los modelos del juego (BRRES convertidos en el Mac, port/modelo.hpp) dibujados con render::. Lo llama nw4r::g3d; quien
// quiera un modelo con otro aspecto (una sombra, una silueta) llama a forma().
#ifndef SW_PORT_DIBUJO_HPP
#define SW_PORT_DIBUJO_HPP

#include "render/render.hpp"

#include "nw4r/g3d.h"

namespace port::dibujo {

// La cámara con la que se dibuja la escena desde aquí. La pone ScnRoot antes de dibujar.
void camara(const nw4r::g3d::Camera& c);
// Lo que quede en la cola GX sale, y mira la cámara de la escena. Falso: no se vería nada.
bool mira();

// ¿Está este modelo convertido?
bool es(const nw4r::g3d::ResShp& forma);
// Una forma con el material del juego, o con lo que lleve cambiado (pSwap). Falso: no estaba convertida.
enum : u32 { kOtraVez = 1u << 16 }; // En ctrl: el material de la llamada anterior, igual
bool material(nw4r::g3d::ResMat mat, nw4r::g3d::ResShp shp, const nw4r::math::MTX34 *pVista, u32 ctrl, nw4r::g3d::Draw1Mat1ShpSwap *pSwap);
// El material de las formas que se dibujen después, en este paso, con ResMat(nullptr): así pinta el juego muchas iguales.
struct Tinte {
    const GXColor *color, *konst;    // Los de TEVREG0 y KCOLOR0; nulo: los del material
    int luces;                       // El conjunto que las ilumina; menos de 0: lo que diga el material
    const nw4r::math::VEC3* sitio;   // Dónde están, delante del ojo; nulo: no se sabe
};
void carga(nw4r::g3d::ResMat mat, nw4r::g3d::ResShp shp, const Tinte& tinte);
// Una de esas muchas iguales, con su sitio delante del ojo y su color en TEVREG1 (la hierba).
void otra(nw4r::g3d::ResShp shp, const nw4r::math::MTX34 *pVista, const GXColorS10& color1);
// Una forma con el aspecto que se dé. Las matrices llevan al ojo: pVista, o las que valgan en G3DState.
void forma(const render::Surface *s, nw4r::g3d::ResShp shp, const nw4r::math::MTX34 *pVista = nullptr);

} // namespace port::dibujo

namespace port::modelo {
// Lo opaco de un modelo, donde esté en el mundo y sin sus materiales: sombras y siluetas. La cámara la pone quien llama.
void silueta(nw4r::g3d::ScnMdlSimple& modelo, const render::Surface* con);
// La caja de los vértices de una forma, puestos con esas matrices (las del modelo, por su número).
void caja(const nw4r::g3d::ResShp& forma, const nw4r::math::MTX34* matrices, nw4r::math::VEC3& min, nw4r::math::VEC3& max);
} // namespace port::modelo

// Lo que nw4r::g3d::G3DState sabe y los registros de la Wii guardaban.
namespace port::estado {

const nw4r::math::MTX34 *matrices(); // De G3DState::SetViewPosNrmMtxArray
unsigned vez();                      // Cambia con cada una de esas llamadas, con la cámara, las luces y la niebla
const nw4r::g3d::FogData *niebla(int id);
struct Luces {
    const render::Light *luz[2];     // En el mundo; nulo: no hay
    std::uint16_t bits[2];           // native::ChannelLight0 << n: cuáles dan en el color y en la alfa
};
// Las del canal 0 son las que iluminan; las del 1, los brillos. De todas las del conjunto, las dos que más llegan a una
// bola con ese sitio (delante del ojo) y ese radio; `cae`: con menos fuerza cuanto más lejos.
const Luces& luces(int conjunto, unsigned canal, nw4r::g3d::AmbLightObj& ambiente, const nw4r::math::VEC3* sitio = nullptr, float radio = 0, bool cae = true);
// Todas las del conjunto, para lo que se ilumina en la CPU. Devuelve cuántas.
unsigned todas(int conjunto, nw4r::g3d::AmbLightObj& ambiente, const render::Light* (&luz)[8]);
// La matriz de la coordenada i de un material, sobre la coordenada, o sobre el sitio o la normal delante del ojo.
// Falso: como está.
bool matrizDe(const nw4r::g3d::ResTexSrt& srt, u32 i, nw4r::math::MTX34& m);

} // namespace port::estado

#endif // SW_PORT_DIBUJO_HPP
