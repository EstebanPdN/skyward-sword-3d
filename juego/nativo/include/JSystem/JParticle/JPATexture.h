#ifndef JPATEXTURE_H
#define JPATEXTURE_H

#include "common.h"
#include "render/native_format.h"

/**
 * @ingroup jsystem-jparticle
 *
 * Una textura de un JPC ya convertido (juego/datos/particulas.py): donde estaba el ResTIMG hay una imagen de la PICA.
 */
struct JPATextureData {
    /* 0x00 */ char mMagic[4];
    /* 0x04 */ u32 mSize;
    /* 0x08 */ u32 field_0x08;
    /* 0x0C */ char mName[0x14];
    /* 0x20 */ native::Image mImage;
};

/**
 * @ingroup jsystem-jparticle
 *
 */
class JPATexture {
public:
    JPATexture(u8 const*);

    const native::Image* getImage() const { return mpImage; }
    void setImage(const native::Image* image) { mpImage = image; }
    const char* getName() const { return mpData->mName; }

private:
    const native::Image* mpImage;    // NULL: no hay nada que enseñar
    const JPATextureData* mpData;
};

#endif /* JPATEXTURE_H */
