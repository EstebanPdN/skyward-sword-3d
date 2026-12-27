#pragma once
// The disc's images in the PICA's own formats.
#include "image.hpp"
#include "render/native_format.h"
#include <compare>
#include <memory>
#include <string>

namespace ww::convert {

// How the port reads an image.
struct ImageUse {
    // A grey image whose alpha is the same grey (I4, I8) may keep the grey alone: where a model's material reads the
    // alpha of such an image, the renderer lets it read the red. Drawing written by hand (menus, effects) does not
    // ask, so its images keep both.
    bool greyAlone{};
    bool levels{};                  // Smaller copies, for surfaces seen at an angle or from far
    std::uint8_t cutout{};          // Pixels under this alpha are not drawn (0: no such test)
    // Drawn by hand and larger than the screen: begins with its half, which is what a picture of 240 rows shows of it.
    bool halved{};
    bool exact{};                   // Not compressed: menus and letters, seen pixel by pixel
    // The format follows the disc's one, so that files hardly grow, and an opaque grey image keeps an alpha of its own.
    bool close{};
    auto operator<=>(const ImageUse&) const = default;
};

struct NativeImage {
    native::Image header{};         // `data` is not set: the file that holds the image places it
    Bytes pixels;                   // All levels, one after the other
    double error{};                 // Root mean square of the colour error, 0 to 255
};

// Encodes an image. alphaFrom: take the alpha from this image instead. Results are shared between equal calls.
std::shared_ptr<const NativeImage> nativeImage(const Image& image, const ImageUse& use, const Image* alphaFrom = nullptr);

struct ImageTotals {
    std::size_t images{}, sourceBytes{}, bytes{};
    std::string text;               // One line for each format, and the worst errors
};
ImageTotals imageTotals();          // Of all different images encoded so far

// For checks that are not about pixels: images keep their format and size but come out black.
void skipPixels();

} // namespace ww::convert
