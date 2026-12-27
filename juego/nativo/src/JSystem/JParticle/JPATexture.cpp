#include "JSystem/JParticle/JPATexture.h"

#include <cstring>

JPATexture::JPATexture(u8 const* pData) {
    mpData = (const JPATextureData*)pData;
    // «dummy» es solo un sitio: ahí va la copia de la pantalla (dParticle::tex_c). Hasta que la haya no se ve nada.
    // Tampoco si el archivo está sin convertir: sus bloques miden otra cosa.
    const bool shown = mpData->mSize == sizeof(JPATextureData) && std::strcmp(getName(), "dummy") != 0;
    mpImage = shown ? &mpData->mImage : NULL;
}
