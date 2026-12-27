#ifndef JPAPEN_H
#define JPAPEN_H

//
// Escrito para este port: con qué se dibujan las partículas. Un cuadro delante del ojo, con una imagen y dos colores,
// prm y env, que el bloque del emisor dice cómo se juntan; a veces con una segunda imagen encima o con otra que dobla la
// primera.
//
// Los colores y las imágenes se quedan hasta que alguien pone otros, como en los registros de la GPU de la Wii: algunos
// emisores dibujan con lo que dejó el anterior.
//

#include "egg/math/eggVector.h"
#include "render/render.hpp"
#include "rvl/GX/GXTypes.h"
#include "rvl/MTX.h"

struct JPABaseShape;
namespace port { struct Ojo; }

class JPAPen {
public:
    typedef EGG::Vector3f Place;             // Contado desde el ojo
    typedef f32 Mtx23_[2][3];                // De coordenadas de imagen

    // ---- Quien manda dibujar un grupo ----
    struct Fog { f32 start, end; u8 color[3]; };
    static void setEye(const port::Ojo&);
    static void setFog(const Fog*);          // NULL: ninguna

    // ---- Un emisor y cada una de sus listas ----
    static void begin(const JPABaseShape*);
    static void beginList(bool child);       // Los hijos llevan su propia imagen
    static void lost();                      // Otro ha podido dibujar algo: hay que volver a poner el ojo
    // Las esquinas de los cuadros, 4 x (x y z); `across`: las de otro que lo cruza, o NULL. `coords`: 4 x (s t).
    static void setCorners(const u8* corners, const u8* across, const u8* coords);
    static void setProjected(const f32 (*prj)[4]); // La imagen se ve a través de la partícula; NULL: va pegada a ella
    static void setScroll(const Mtx23_);     // Mueve las coordenadas de la imagen; NULL: tal cual
    static void setBend(const f32* matrix, s8 exponent); // La tercera imagen dobla la primera; NULL: no
    static void setBendScroll(const Mtx23_);
    static void setSecond(bool on);          // La cuarta imagen multiplica a la primera
    static void setWidth(f32 sixths);        // De las líneas y los puntos, en sextos de píxel del juego

    // ---- Para todos ----
    static void setPrm(const GXColor&);
    static void setEnv(const GXColor&);
    static void setImage(GXTexMapID, const native::Image*); // 0 la del emisor, 1 la de los hijos, 2 la que dobla, 3 la segunda

    // ---- Dibujar ----
    static void drawShape(const Mtx toEye);  // Los cuadros de setCorners()
    static void drawLine(const Place& from, const Place& to);
    static void drawPoint(const Place&);
    // Parejas de puntos, cada una unida a la anterior: a la izquierda s = 0, a la derecha s = 1.
    class Band {
    public:
        Band() : mCount(0) {}
        void add(const Place& left, const Place& right, f32 t);

    private:
        Place mLeft, mRight;
        f32 mT;
        u32 mCount;
    };
};

#endif /* JPAPEN_H */
