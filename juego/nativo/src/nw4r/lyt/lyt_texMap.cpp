#include "nw4r/lyt/lyt_texMap.h"

#include "port/lapiz.hpp"
#include "rvl/OS.h"

namespace nw4r {
namespace lyt {

void TexMap::ReplaceImage(TPLPalette *pal, u32 id) {
    if ((u32)pal->descriptors < 0x80000) { // Not yet converted from offsets to pointers
        TPLBind(pal);
        for (u32 i = 0; i < pal->numImages; i++) {
            const native::Image &im = *reinterpret_cast<const native::Image *>(TPLGet(pal, i)->texHeader->data);
            if (im.reserved1 != port::imagen::kMarca) {
                OSPanic(__FILE__, __LINE__, "un TPL sin convertir (datos/pantallas.py)");
            }
            port::lapiz::escrita(port::imagen::pixeles(im), im.dataSize);
        }
    }
    Cambia(*reinterpret_cast<const native::Image *>(TPLGet(pal, id)->texHeader->data));
}

} // namespace lyt
} // namespace nw4r
