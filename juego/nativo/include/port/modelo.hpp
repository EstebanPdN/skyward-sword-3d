// Lo que el Mac deja en los modelos del juego (BRRES) en el sitio de las listas de registros, las listas de dibujo y las
// texturas de la Wii. Lo escribe convert/src/brres_native.cpp y lo lee nativo/src/nw4r/g3d. Los registros del disco
// conservan su sitio y su tamaño: el juego los copia enteros y los busca por nombre.
#ifndef SW_PORT_MODELO_HPP
#define SW_PORT_MODELO_HPP

#include "render/native_format.h"

#include <cstddef>
#include <cstring>

namespace port::modelo {

constexpr std::uint32_t kMarca = 0x4C444D53; // "SMDL"
constexpr std::uint32_t kImagen = 0x474D494E; // En Image::reserved1: la imagen es de la PICA (port/imagen.hpp)

// El tinte de las pruebas del Reino Silencioso: el original cambia de sitio los canales de imágenes y vértices.
enum Trueque : std::uint8_t { Ninguno, RojoVerdeVerde, VerdeVerdeRojo };

// Lo que no cabe en la PICA de una vez: lo que una imagen suma (un borde de luz) o quita (nubes, sombras) se dibuja encima de
// lo demás, con un aspecto propio del que se guarda solo lo que usa.
struct Aparte {
    std::uint8_t modo;               // 0 nada, 1 suma, 2 multiplica, 3 resta
    std::uint8_t sobra[3];
    std::uint8_t datos[184];
};
constexpr unsigned kCabeza = offsetof(native::Look, stage);
inline unsigned mide(const native::Look& l) { return kCabeza + l.stageCount * sizeof *l.stage + l.derivedCount * sizeof *l.derived; }
inline void cierra(Aparte& a, const native::Look& l) { // mide(l) <= sizeof a.datos
    std::memcpy(a.datos, &l, kCabeza + l.stageCount * sizeof *l.stage);
    std::memcpy(a.datos + kCabeza + l.stageCount * sizeof *l.stage, l.derived, l.derivedCount * sizeof *l.derived);
}
inline void abre(const Aparte& a, native::Look& l) {
    std::memset(&l, 0, sizeof l);
    std::memcpy(static_cast<void*>(&l), a.datos, kCabeza);
    std::memcpy(l.stage, a.datos + kCabeza, l.stageCount * sizeof *l.stage);
    std::memcpy(l.derived, a.datos + kCabeza + l.stageCount * sizeof *l.stage, l.derivedCount * sizeof *l.derived);
}

// En ResTevData, en el sitio de ResTevDL: cómo se juntan colores, imágenes y luz.
struct Aspecto {
    native::Look look;               // coordinate[u].matrix: la coordenada del material (0-7) que usa la unidad u
    std::uint8_t vale;               // Bit 0: hay con qué dibujarlo. 1-2: canales cambiados (Trueque), los pone el juego
    std::uint8_t canal;              // Cuál de los dos canales de color da la luz
    std::uint8_t normales;           // Alguna imagen se coloca con la normal o el sitio de cada vértice
    std::uint8_t niebla;             // Tiene en cuenta la niebla
    std::uint8_t orden[16][2];       // De cada etapa del disco: su coordenada y su imagen, 0xFF ninguna. El juego lo pregunta
    std::uint32_t marca;             // kMarca
    Aparte aparte;
};
static_assert(sizeof(Aspecto) == 0x1E0);

// En el sitio de ResPixDL. Lo que el juego pone y pregunta va con sus números; estado, con los de la PICA.
struct Pixel {
    native::PixelState estado;       // Sin las caras que se quitan, que están en ResGenModeData
    std::uint8_t z;                  // Bit 0 se compara, 1-3 cómo, 4 se escribe
    std::uint8_t mezcla;             // Bits 0-1 clase, 2-4 factor de lo que se dibuja, 5-7 de lo que había
    std::uint8_t logica;
    std::uint8_t compara;            // De la alfa: bits 0-2 la primera, 3-5 la segunda, 6-7 cómo se juntan
    std::uint8_t referencia[2];
    std::uint8_t alfaPuesta, alfa;   // Alfa fija que el original deja en la imagen
};
static_assert(sizeof(Pixel) == 0x20);

// En el sitio de ResTevColorDL.
struct Colores {
    std::int16_t color[3][4];        // C0, C1, C2
    std::uint8_t konst[4][4];        // K0 a K3
    std::uint8_t hayColor, hayKonst; // Un bit por cada uno que el material pone
    std::uint8_t sobra[2];
    std::uint32_t marca;             // kMarca
};
static_assert(sizeof(Colores) <= 0x80);

// Las palabras de los canales de color (Chan::paramChanCtrlC y A): abajo native::ChannelBit, arriba la del disco, que es
// la que el juego cambia y pregunta.
// Los modelos sin convertir tienen solo la del disco.
constexpr std::uint32_t delDisco(std::uint32_t palabra) { return palabra >> 16 ? palabra >> 16 : palabra; }
constexpr std::uint32_t canalDe(std::uint32_t disco) { return (disco >> 1 & 1) | (disco & 1) << 1 | (disco >> 6 & 1) << 2 | disco << 16; }

// Los números del juego para mezclar y comparar, en las palabras de la PICA. En ella lo cercano vale más.
constexpr std::uint32_t mezclaDe(unsigned clase, unsigned de, unsigned a) {
    using native::Factor;
    constexpr Factor kDe[8]{Factor::Zero, Factor::One, Factor::Destination, Factor::OneMinusDestination, Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha};
    constexpr Factor kA[8]{Factor::Zero, Factor::One, Factor::Source, Factor::OneMinusSource, Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha};
    return clase == 1 ? native::blendWord(kDe[de & 7], kA[a & 7]) : clase == 3 ? native::blendWord(Factor::One, Factor::One) | 2u | 2u << 8 : native::kNoBlend;
}
constexpr std::uint32_t profundidadDe(unsigned z, std::uint32_t mezcla) {
    using native::Compare;
    constexpr Compare kZ[8]{Compare::Never, Compare::Greater, Compare::Equal, Compare::GreaterEqual, Compare::Less, Compare::NotEqual, Compare::LessEqual, Compare::Always};
    const std::uint32_t color = native::kWriteColor | (mezcla == native::kNoBlend ? native::kWriteAlpha : 0);
    return z & 1 ? native::depthWord(kZ[z >> 1 & 7], color | (z >> 4 & 1 ? native::kWriteDepth : 0)) : color;
}
// La prueba de alfa del juego son dos comparaciones juntas; la de la PICA, una: la que más se parezca.
constexpr std::uint32_t alfaDe(unsigned compara, unsigned ref0, unsigned ref1) {
    using native::Compare;
    constexpr Compare kC[8]{Compare::Never, Compare::Less, Compare::Equal, Compare::LessEqual, Compare::Greater, Compare::NotEqual, Compare::GreaterEqual, Compare::Always};
    const unsigned c[2]{compara & 7, compara >> 3 & 7}, r[2]{ref0, ref1}, op = compara >> 6 & 3;
    const auto pasa = [](unsigned como, unsigned a, unsigned b) { return (como & 1 && a < b) || (como & 2 && a == b) || (como & 4 && a > b); };
    unsigned pasan = 0, mal[2]{};
    for (unsigned a = 0; a < 256; ++a) {
        const bool x = pasa(c[0], a, r[0]), y = pasa(c[1], a, r[1]), z = op == 0 ? x && y : op == 1 ? x || y : op == 2 ? x != y : x == y;
        pasan += z, mal[0] += x != z, mal[1] += y != z;
    }
    if (pasan == 256 || !pasan) return native::alphaWord(pasan ? Compare::Always : Compare::Never, 0);
    const unsigned n = mal[1] < mal[0];
    return native::alphaWord(kC[c[n]], r[n]);
}
inline bool es(const Pixel& p) { return p.estado.operation == native::kBlending; }
inline bool es(const Colores& c) { return c.marca == kMarca; }
inline bool es(const Aspecto& a) { return a.marca == kMarca; }
inline void rehaz(Pixel& p) { // Después de cambiar la mezcla o la profundidad
    p.estado.operation = native::kBlending, p.estado.logic = 0;
    p.estado.blend = mezclaDe(p.mezcla & 3, p.mezcla >> 2, p.mezcla >> 5);
    p.estado.depth = profundidadDe(p.z, p.estado.blend);
}

// En ResShpData::tagPrimDL: {kMarca, número de la forma, sitio del native::Model desde la etiqueta}.

} // namespace port::modelo

#endif // SW_PORT_MODELO_HPP
