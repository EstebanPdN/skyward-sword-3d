#ifndef NW4R_LYT_TEXMAP_H
#define NW4R_LYT_TEXMAP_H
// PORT: an image of a material is the renderer's own record; the converter made it from the TPL (datos/pantallas.py).
#include "common.h"
#include "port/imagen.hpp"
#include "rvl/GX.h" // IWYU pragma: export
#include "rvl/TPL/TPL.h"

namespace nw4r {
namespace lyt {

class TexMap {
public:
    TexMap() : mBordeS(0), mBordeT(0) {
        port::imagen::vacia(mImagen);
    }
    TexMap(TPLPalette *pTPLPalette, u32 id) : TexMap() {
        Set(pTPLPalette, id);
    }
    TexMap(const TexMap &t) { // A record is never copied with '=': it says where its pixels are from itself
        *this = t;
    }
    TexMap &operator=(const TexMap &t) {
        port::imagen::pon(mImagen, t.mImagen);
        mBordeS = t.mBordeS;
        mBordeT = t.mBordeT;
        return *this;
    }

    void Get(GXTexObj *pTexObj) const {
        port::imagen::pon(*pTexObj, mImagen);
    }
    void Set(const TexMap &t) {
        *this = t;
    }
    void Set(const GXTexObj &texObj) {
        if (port::imagen::es(texObj)) {
            const native::Image &i = port::imagen::de(texObj);
            Cambia(i);
            SetWrapMode((GXTexWrapMode)i.wrapS, (GXTexWrapMode)i.wrapT);
        }
    }
    void Set(TPLPalette *pal, u32 id) {
        ReplaceImage(pal, id);
    }

    // The new image takes over how the old one repeats.
    void ReplaceImage(const TexMap &t) {
        Cambia(t.mImagen);
    }
    void ReplaceImage(const GXTexObj &texObj) {
        if (port::imagen::es(texObj)) { // Not one of GXInitTexObj's, whose pixels nobody here can read
            Cambia(port::imagen::de(texObj));
        }
    }
    void ReplaceImage(TPLPalette *pal, u32 id);

    void SetNoWrap(const TexMap &t) {
        ReplaceImage(t);
    }

    const native::Image &GetImagen() const {
        return mImagen;
    }
    void *GetImage() const {
        return const_cast<void *>(port::imagen::pixeles(mImagen));
    }
    u16 GetWidth() const {
        return mImagen.width;
    }
    u16 GetHeight() const {
        return mImagen.height;
    }
    GXTexWrapMode GetWrapModeS() const {
        return (GXTexWrapMode)mBordeS;
    }
    GXTexWrapMode GetWrapModeT() const {
        return (GXTexWrapMode)mBordeT;
    }
    void SetWrapMode(GXTexWrapMode wrapS, GXTexWrapMode wrapT) {
        mBordeS = wrapS;
        mBordeT = wrapT;
        port::imagen::repite(mImagen, mBordeS, mBordeT);
    }

private:
    void Cambia(const native::Image &i) {
        port::imagen::pon(mImagen, i);
        port::imagen::repite(mImagen, mBordeS, mBordeT);
        // The disc's images were made for a picture half again as large: here each is shrunk, so always smoothly.
        port::imagen::filtra(mImagen, 1, 1);
    }

    native::Image mImagen; // at 0x00
    u8 mBordeS, mBordeT;   // at 0x20, as asked for: not every image can repeat
};
} // namespace lyt
} // namespace nw4r

#endif
