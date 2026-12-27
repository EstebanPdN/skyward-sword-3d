// What the Mac leaves in the files of the game's screens (datos/pantallas.cpp writes it, nw4r::lyt and nw4r::ut read it).
// The files keep their blocks; three things inside them are the port's: how a material looks, the images and the letters.
#ifndef PORT_PANTALLA_HPP
#define PORT_PANTALLA_HPP

#include "render/native_format.h"

namespace port::pantalla {

constexpr std::uint32_t kImagen = 0x474D494E; // Image::reserved1 of every image, as in port/imagen.hpp

// How the materials of a file that work alike put their colours and images together. The colours, the images and where these
// lie are the material's own, since animations change them.
struct Aspecto {
    native::Look look;       // coordinate[u].matrix: which of the material's movements that image follows, 0xFF none
    native::PixelState pixel;
    std::uint8_t colores;    // What the look reads. Bits 0 to 2: C0 to C2. Bits 3 to 6: K0 to K3. Bit 7: kSeApaga
    std::uint8_t movido;     // 0xFF: every image follows the same movement (or none), this one, and the vertices can do it. 0xFE: each its own
    std::uint8_t reserva[2];
};
static_assert(sizeof(Aspecto) == 252 + 24 + 4);

constexpr std::uint8_t kSeApaga = 128;     // Aspecto::colores: with an alpha of 0 in the vertices nothing is left to be seen
constexpr std::uint8_t kSinMover = 0xFF, kCadaUna = 0xFE; // Aspecto::movido besides the number of a movement

// A size of a font's letters. A font file has as many as its glyph block's sheetNum says, the smallest first; sheetImage leads to
// them. In a font of greys L is how much of a texel lies inside the letter, A how much is covered at all, outline included.
struct Hojas {
    std::uint16_t columnas, filas;   // Cells of a sheet
    std::uint16_t pasoX, pasoY;      // Texels from one cell to the next; the letter starts `margen` inside
    std::uint16_t ancho, alto;       // Of a sheet
    std::uint16_t margen;
    std::uint16_t escala;            // Texels for each texel of the disc's font, in 1/256
    std::uint32_t hojas;
    std::int32_t imagenes;           // Its native::Image records, from this one
};
static_assert(sizeof(Hojas) == 24);

inline const native::Image* imagenes(const Hojas& h) { return reinterpret_cast<const native::Image*>(reinterpret_cast<const std::uint8_t*>(&h) + h.imagenes); }

} // namespace port::pantalla

#endif // PORT_PANTALLA_HPP
