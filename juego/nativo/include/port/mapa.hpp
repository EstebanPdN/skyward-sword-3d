// The ground of the map screen: the triangles of the collision meshes, seen straight from above. The original draws them
// where nobody sees it and copies the result into a texture, which the layout then shows like any other. So do we: the
// picture is drawn at the start of a step, kept in memory of our own, and the scene goes on with an empty one.
//
// The triangles do not move while the map is open: they go to the GPU's side of the memory once and stay there.
#ifndef PORT_MAPA_HPP
#define PORT_MAPA_HPP

#include "render/render.hpp"

namespace port::mapa {

const native::Image* crea();         // Memory for the picture. Null: none left
bool quita();                        // False: this step still shows it, ask again in the next one
const native::Image* dibujo();       // The picture as an image that covers the screen

// Between these two all goes into the picture. `radio`: how far the shadow around the ground reaches, in the original's
// pixels. `filo`: a line of that colour, as strong as its alpha, where the ground ends or makes a step.
void empieza(const render::Matrix& vista, const float proyeccion[4][4], const std::uint8_t (&fondo)[4]);
void aparta();                       // Keeps what is drawn so far, to lay it over another ground:
void funde(std::uint8_t alfa);       // as strong as `alfa` says
void acaba(float radio, const std::uint8_t (&filo)[4]);

// What the next triangles look like. The ground's own images hold four tiles, from the lowest place to the highest one.
void altura(float baja, float alta);
void suelo(const void* bti, std::uint8_t alfa, bool prueba); // `prueba`: the colours of the silent realms
void sombra(std::uint8_t alfa);      // Rooms where nobody has been
struct Capa { float ancho, x, z; };  // A pattern of that width that has moved that far
void agua(const void* bti, const Capa (&capa)[2], const std::uint8_t (&oscuro)[4], const std::uint8_t (&claro)[4], const std::uint8_t (&luz)[4]);

// All triangles of one kind in one mesh. When they are known already they are drawn from there and `sabida` says so.
class Malla {
public:
    Malla(const void* de, int clase, bool visto);
    ~Malla();                        // Draws them
    Malla(const Malla&) = delete;
    Malla& operator=(const Malla&) = delete;
    bool sabida;
private:
    unsigned primera_;
};
void cinta(const float* puntos, int cuantos); // A strip of triangles that the game keeps itself: rails
void triangulos(int puntos);         // Room for the next ones
void punto(float x, float y, float z);

} // namespace port::mapa

#endif // PORT_MAPA_HPP
