// Imágenes grises que la CPU tiene que leer. La Wii podía mover las coordenadas de una imagen con los puntos de otra,
// píxel a píxel; la PICA no, así que el port lee esa otra y mueve las coordenadas en los vértices. Se lee muchas veces por
// paso: cada imagen se deja preparada en pequeño la primera vez.
#ifndef SW_PORT_TEXELS_HPP
#define SW_PORT_TEXELS_HPP

#include "render/native_format.h"

#include <cstddef>

namespace texels {

struct Small {
    static constexpr int kSide = 32;
    const native::Image* image;      // De quién es; nulo: sitio libre
    unsigned used;                   // Cuándo se pidió por última vez
    std::uint8_t widthLog2, heightLog2, wrapS, wrapT;
    std::int8_t value[kSide * kSide][2]; // Alfa y gris, menos 128: de arriba abajo, como en los archivos del juego
};

// Nulo si no es gris (L4, L8, LA4, LA8). Lo que devuelve vale hasta la siguiente llamada.
const Small* small(const native::Image& image);
// La memoria de estas imágenes ha pasado a ser otra cosa.
void forget(const void* at, std::size_t size);

inline int below(float v) {          // std::floor es una llamada
    const int whole = int(v);
    return whole - (v < float(whole));
}
inline int wrapped(int at, int size, unsigned wrap) {
    if (wrap == 0) return at < 0 ? 0 : at >= size ? size - 1 : at;
    if (wrap == 1) return at & (size - 1);
    at &= 2 * size - 1;
    return at < size ? at : 2 * size - 1 - at;
}
// Entre sus puntos, como lo enseña la GPU: alfa y gris, de -128 a 127.
inline void read(const Small& t, float s, float v, float& alpha, float& grey) {
    const int width = 1 << t.widthLog2, height = 1 << t.heightLog2;
    const float x = s * float(width) - 0.5f, y = v * float(height) - 0.5f;
    const int left = below(x), top = below(y);
    const float partX = x - float(left), partY = y - float(top);
    const int x0 = wrapped(left, width, t.wrapS), x1 = wrapped(left + 1, width, t.wrapS);
    const auto* row0 = t.value + (wrapped(top, height, t.wrapT) << t.widthLog2);
    const auto* row1 = t.value + (wrapped(top + 1, height, t.wrapT) << t.widthLog2);
    const auto mixed = [&](int k) {
        const float a = float(row0[x0][k]) + float(row0[x1][k] - row0[x0][k]) * partX;
        const float b = float(row1[x0][k]) + float(row1[x1][k] - row1[x0][k]) * partX;
        return a + (b - a) * partY;
    };
    alpha = mixed(0), grey = mixed(1);
}

} // namespace texels

#endif // SW_PORT_TEXELS_HPP
