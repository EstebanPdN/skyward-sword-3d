// The game's films as the port keeps them, and what unpacks them. On the disc they are THP files, pictures of 608 x 464
// that the port's screen cannot show and 1.9 GB of them; the Mac (datos/cine.cpp) makes them as large as they are seen.
//
// A picture is packed as in a JPEG, without its headers: blocks of 8 x 8 pixels as waves, first all of the brightness, then
// blue, then red at half the size, each from the upper left. One set of steps and codes serves the whole film. The sound
// is the disc's own: 32000 values a second for each side, four bits each.
#ifndef PORT_CINE_HPP
#define PORT_CINE_HPP

#include <cstddef>
#include <cstdint>

namespace port::cine {

constexpr std::uint32_t kMarca = 0x31434153; // "SAC1"
constexpr int kPantallaAncho = 400, kPantallaAlto = 240; // The films that tell the story
constexpr int kPistaAncho = 288, kPistaAlto = 168;       // The hints, which lie in the middle of a black screen

// All numbers with the lowest byte first.
struct Codigos { std::uint8_t cuantos[16], simbolo[256]; }; // How many codes have 1 to 16 bits, and what they mean
struct Cabeza {
    std::uint32_t marca;
    std::uint16_t ancho, alto;
    std::uint32_t cuadros, milesimas;    // Pictures, and how many of them in 1000 seconds
    std::uint32_t muestras;              // Sound of one picture at the most; 0: a silent film
    std::uint32_t primero, mayor;        // Bytes of the first block, and of the largest one
    std::uint32_t libre;
    std::uint8_t paso[2][64];            // Of brightness and of colour, in the order of the data
    Codigos codigos[4];                  // Brightness: first values, waves; colour: the same
};
static_assert(sizeof(Cabeza) % 32 == 0);
// Blocks follow the head, one for each picture, at multiples of 32: this, the picture, and at a multiple of 4 the sound.
struct Bloque { std::uint32_t siguiente, imagen, muestras, voz; }; // Bytes of the next block, of the picture; values and bytes of the sound for each side
struct Voz { std::int16_t peso[2][8][2], antes[2][2]; };           // And then the left side, the right side

// Where the values of a block's list belong: eight rows of eight, from the slow waves to the fine ones.
constexpr std::uint8_t kOrden[64]{
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// Unpacked: one image L8 for the GPU, which makes the colours itself. Brightness, blue and red side by side.
constexpr unsigned kFichaAncho = 1024, kFichaAlto = 256, kFicha = kFichaAncho * kFichaAlto;

class Descifrador {
public:
    bool empieza(const Cabeza& c);       // False: these codes cannot be
    // Reads up to four bytes past the end. False: damaged, and the picture is unfinished. Whoever calls sees to the cache.
    bool imagen(const std::uint8_t* datos, std::size_t n, std::uint8_t* pixeles) const;
    unsigned ancho() const { return ancho_; }
    unsigned alto() const { return alto_; }

private:
    static constexpr unsigned kMira = 10; // Bits looked at at once
    // An entry of the table: bits 0-4 the length of code and value together (0: a longer code), 8-11 the zeros in front, 12-15
    // the length of a value that is still to be read (then bits 0-4 are the code alone), 16-31 the value.
    struct Tabla {
        std::uint32_t entrada[1 << kMira];
        std::int32_t ultimo[18];         // The greatest code of each length, with ones behind it up to 16 bits
        std::int32_t salto[17];          // From a code of a length to its place among the symbols
        std::uint8_t simbolo[256];
    };
    struct Bits { const std::uint8_t* datos; std::uint32_t en; };
    static bool tabla(Tabla& t, const Codigos& c);
    static std::uint32_t valor(Bits& b, const Tabla& t);

    Tabla tablas_[4];
    std::int32_t paso_[2][64];
    unsigned ancho_ = 0, alto_ = 0;
};

// The sound of a block, left and right by turns.
void suena(const Voz& v, const std::uint8_t* datos, unsigned bytes, unsigned muestras, std::int16_t* sale);

} // namespace port::cine

#endif // PORT_CINE_HPP
