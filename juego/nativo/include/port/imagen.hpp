// Images in the game's own structures: where the game keeps a GXTexObj (32 bytes) there is a native::Image (32 bytes),
// the record that the renderer reads. The names of the game's types stay, what they hold is the port's.
//
// A record says where its pixels are by the distance from itself. So it is never copied with '=': pon() does it.
#ifndef PORT_IMAGEN_HPP
#define PORT_IMAGEN_HPP

#include "render/render.hpp"

#include "rvl/GX/GXTexture.h"

namespace port::imagen {

using native::Image;
static_assert(sizeof(GXTexObj) == sizeof(Image) && alignof(GXTexObj) >= alignof(Image));

// Tells a record from what GXInitTexObj wrote, as long as some files of the game still call it (sistema/gx.cpp reads it).
constexpr std::uint32_t kMarca = 0x474D494E; // "NIMG", in Image::reserved1

inline Image& de(GXTexObj& o) { return reinterpret_cast<Image&>(o); }
inline const Image& de(const GXTexObj& o) { return reinterpret_cast<const Image&>(o); }
inline bool es(const GXTexObj& o) { return de(o).reserved1 == kMarca; }

// ---- Where the pixels are ----

inline const void* pixeles(const Image& i) { return i.data ? reinterpret_cast<const std::uint8_t*>(&i) + i.data : nullptr; }
inline void pixeles(Image& i, const void* p) { // A multiple of 128 bytes, in linear memory
    i.data = p ? std::int32_t(static_cast<const std::uint8_t*>(p) - reinterpret_cast<const std::uint8_t*>(&i)) : 0;
}

inline void pon(Image& a, const Image& b) {
    const void* p = pixeles(b);
    a = b;
    pixeles(a, p);
    a.reserved1 = kMarca;
}
inline void pon(GXTexObj& a, const Image& b) { pon(de(a), b); }
inline void pon(GXTexObj& a, const GXTexObj& b) {
    if (es(b)) pon(de(a), de(b));
    else a = b;                      // Still one of GXInitTexObj's
}
inline void vacia(Image& i) { i = {}, i.reserved1 = kMarca; } // The renderer shows white
inline void vacia(GXTexObj& o) { vacia(de(o)); }

// What has been drawn so far (render::copyPicture), as an image of the size that the game believes it has.
inline void cuadro(Image& i, render::Copy cual, unsigned ancho, unsigned alto) {
    vacia(i);
    i.flags = native::ImageFrame;
    i.picture = std::uint8_t(cual);
    i.width = std::uint16_t(ancho), i.height = std::uint16_t(alto);
    i.minFilter = i.magFilter = i.levels = 1;
}

// ---- How it is read ----
// The numbers are those of the game's files. Edges: 0 clamp, 1 repeat, 2 mirror. Filters: 0 nearest, 1 linear; from far
// also 2 to 5, with smaller levels (nearest or linear, and the same between two levels).

inline void repite(Image& i, unsigned s, unsigned t) {
    // The PICA repeats what fills the memory's width: an image that does not would show its padding.
    const auto entera = [](unsigned lado, unsigned log2, bool toda) { return toda || lado == 1u << log2; };
    i.wrapS = std::uint8_t(entera(i.width, i.widthLog2 + i.halved, i.flags & native::ImageWholeS) ? s & 3 : 0);
    i.wrapT = std::uint8_t(entera(i.height, i.heightLog2 + i.halved, i.flags & native::ImageWholeT) ? t & 3 : 0);
}
inline void filtra(Image& i, unsigned lejos, unsigned cerca) { i.minFilter = std::uint8_t(lejos), i.magFilter = std::uint8_t(cerca & 1); }
inline void niveles(Image& i, float menor, float mayor, float sesgo) { // Limits and shift, in levels
    const auto octavos = [](float v) { return std::uint8_t(v <= 0 ? 0 : v >= 31 ? 248 : v * 8 + 0.5f); };
    i.minLevel = octavos(menor), i.maxLevel = octavos(mayor);
    i.levelBias = std::int16_t(sesgo * 100);
}

// ---- Sizes, as on the disc ----

inline unsigned ancho(const GXTexObj& o) { return de(o).width; }
inline unsigned alto(const GXTexObj& o) { return de(o).height; }
inline bool mismoTam(const Image& a, const Image& b) { return a.width == b.width && a.height == b.height; }
inline bool mismoTam(const GXTexObj& a, const GXTexObj& b) { return mismoTam(de(a), de(b)); }
inline bool misma(const Image& a, const Image& b) { return pixeles(a) == pixeles(b) && a.flags == b.flags && a.picture == b.picture; }

// ---- On a surface ----
// Surface::image points at a record that must stay as it is until the step has been drawn. A record in a file does. One
// that the game may change is kept for the step: that is what ata() does.

inline const Image* guarda(const Image& i) {
    auto* a = render::keep<Image>();
    if (a) pon(*a, i);
    return a;                        // Null, no room left in this step: white
}
inline void ata(render::Surface& s, unsigned unidad, const Image& i, const render::Matrix* matriz = nullptr) {
    s.image[unidad] = guarda(i);
    s.texture[unidad] = matriz;
}
inline void ata(render::Surface& s, unsigned unidad, const GXTexObj& o, const render::Matrix* matriz = nullptr) { ata(s, unidad, de(o), matriz); }

} // namespace port::imagen

#endif // PORT_IMAGEN_HPP
