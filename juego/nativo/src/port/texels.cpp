#include "port/texels.hpp"

#include <algorithm>

namespace texels {
namespace {

using native::PixelFormat;

constexpr unsigned kMost = 24;       // Imágenes que doblan a otras a la vez
Small gTables[kMost];
unsigned gClock;

struct Texel { int alpha, grey; };
Texel texel(const native::Image& image, const std::uint8_t* data, int column, int row) {
    const unsigned width = 1u << image.widthLog2, height = 1u << image.heightLog2;
    const unsigned place = native::texelIndex(unsigned(column), height - 1 - unsigned(row), width); // La última fila va primero
    switch (image.format) {
    case PixelFormat::LA8: return {data[2 * place], data[2 * place + 1]};
    case PixelFormat::LA4: return {(data[place] & 15) * 17, (data[place] >> 4) * 17};
    case PixelFormat::L4: { const int v = (data[place >> 1] >> 4 * (place & 1) & 15) * 17; return {v, v}; }
    default: return {data[place], data[place]};
    }
}

int sideLog2(int used) {             // Lo que cabe en la tabla
    int log2 = 0;
    while ((1 << log2) < used && (1 << log2) < Small::kSide) ++log2;
    return log2;
}

void make(Small& t, const native::Image& image) {
    const auto* data = reinterpret_cast<const std::uint8_t*>(&image) + image.data;
    const int usedWidth = image.flags & native::ImageWholeS ? 1 << image.widthLog2 : image.width;
    const int usedHeight = image.flags & native::ImageWholeT ? 1 << image.heightLog2 : image.height;
    t.image = &image;
    t.widthLog2 = std::uint8_t(sideLog2(usedWidth)), t.heightLog2 = std::uint8_t(sideLog2(usedHeight));
    t.wrapS = image.wrapS, t.wrapT = image.wrapT;
    const int width = 1 << t.widthLog2, height = 1 << t.heightLog2;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) { // La media de los puntos que caen en este
            const int x0 = x * usedWidth / width, x1 = std::max(x0 + 1, (x + 1) * usedWidth / width);
            const int y0 = y * usedHeight / height, y1 = std::max(y0 + 1, (y + 1) * usedHeight / height);
            int alpha = 0, grey = 0;
            for (int j = y0; j < y1; ++j)
                for (int i = x0; i < x1; ++i) {
                    const Texel v = texel(image, data, i, j);
                    alpha += v.alpha, grey += v.grey;
                }
            const int count = (x1 - x0) * (y1 - y0);
            auto& out = t.value[y << t.widthLog2 | x];
            out[0] = std::int8_t(alpha / count - 128), out[1] = std::int8_t(grey / count - 128);
        }
}

} // namespace

const Small* small(const native::Image& image) {
    if (!image.data || (image.format != PixelFormat::LA8 && image.format != PixelFormat::LA4 && image.format != PixelFormat::L8 && image.format != PixelFormat::L4)) return nullptr;
    ++gClock;
    Small* oldest = gTables;
    for (Small& t : gTables) {
        if (t.image == &image) {
            t.used = gClock;
            return &t;
        }
        if (oldest->image && (!t.image || t.used < oldest->used)) oldest = &t;
    }
    make(*oldest, image);
    oldest->used = gClock;
    return oldest;
}

void forget(const void* at, std::size_t size) {
    const auto from = reinterpret_cast<std::uintptr_t>(at);
    for (Small& t : gTables)
        if (reinterpret_cast<std::uintptr_t>(t.image) - from < size) t.image = nullptr;
}

} // namespace texels
