// Quién mira: la cámara y el trozo de pantalla de lo que el juego dibuja a mano con render::. Las medidas del juego son
// las de su imagen de 608 x 456; aquí se pasan a los 400 x 240 de la 3DS.
#ifndef SW_PORT_OJO_HPP
#define SW_PORT_OJO_HPP

#include "render/render.hpp"

namespace nw4r { namespace g3d { class Camera; } }

namespace port {

struct Ojo {
    render::Matrix vista;            // Del mundo al ojo
    float proy[4][4];                // Como las del juego: -1 cerca, 0 lejos
    float x, y, ancho, alto;         // En la pantalla de la 3DS
    int tx, ty, tAncho, tAlto;       // Lo que no se dibuja fuera
    bool plano;                      // Menús y pantalla entera: ni mundo ni profundidad
};

// Una cámara de la escena.
void ojoDe(Ojo& ojo, const nw4r::g3d::Camera& camara);
// Pantalla entera con una proyección plana; con la de los registros del juego si no se da ninguna.
void ojoPlano(Ojo& ojo, const float proy[4][4]);
void ojoPlano(Ojo& ojo);
// Vacía lo que quede en la cola GX, abre el paso y pone este ojo. Falso: no se vería nada.
bool mira(const Ojo& ojo, render::Slot hueco = render::Slot::Scene);

// Lo que se acerca al ojo todo lo que se dibuje con ojoDe(), en partes de la profundidad entera (negativo: más cerca). El
// juego lo cambia a mitad de la escena (UnkDepthOffsetProc) para que sombras y calcomanías ganen al suelo que tapan.
extern float gAcerca;

// Si lo opaco que se dibuje ahora deja su alfa en la imagen (kNoBlend) o la borra (kCover). Con ella luego brilla más
// (EGG::DrawPathBloom). El juego lo enciende para Link, la gente y algunos objetos, y no para el escenario.
extern bool gAlfa;

// La niebla de la escena, como distancias desde el ojo.
struct Niebla {
    float desde, hasta;
    unsigned char color[3];
    // Cuánta hay a esa distancia: 0 nada, 1 solo niebla.
    float a(float lejos) const { const float f = (lejos - desde) / (hasta - desde); return f < 0 ? 0 : f > 1 ? 1 : f; }
};
bool nieblaDe(Niebla& niebla, unsigned cual = 0); // Falso: no hay
// La misma, para un aspecto hecho con fogged().
inline render::Surface conNiebla(render::Surface s) {
    Niebla niebla;
    if (nieblaDe(niebla)) {
        s.fogStart = niebla.desde, s.fogEnd = niebla.hasta;
        for (unsigned k = 0; k < 3; ++k) s.colors.fog[k] = niebla.color[k];
    }
    return s;
}

} // namespace port

#endif // SW_PORT_OJO_HPP
