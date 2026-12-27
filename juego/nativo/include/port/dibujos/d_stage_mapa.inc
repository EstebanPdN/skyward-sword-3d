// El suelo de la pantalla del mapa. El original lo pinta en el búfer de la imagen antes que la escena y se lo lleva a una
// textura; aquí igual, a una imagen nuestra (port/mapa.hpp). mpCpuTexture apunta a ella.
#include "port/mapa.hpp"

bool MapRelated::createTexture() {
    mpCpuTexture = reinterpret_cast<EGG::TextureBuffer *>(const_cast<native::Image *>(port::mapa::crea()));
    return mpCpuTexture != nullptr;
}

void MapRelated::removeTexture() {
    if (mpCpuTexture != nullptr && port::mapa::quita()) {
        mpCpuTexture = nullptr; // Si no, este paso aún la enseña: se vuelve a pedir en el siguiente
    }
}

bool MapRelated::fn_801B5970(GXTexObj *tex) const {
    if (mpCpuTexture == nullptr) {
        return false;
    }
    port::imagen::pon(*tex, *reinterpret_cast<const GXTexObj *>(port::mapa::dibujo()));
    return true;
}

void MapRelated::drawMap(mMtx_c *mtx, int param) {
    dStage_c::GetInstance()->drawMap(mtx, param);
}

void MapRelated::preDrawStage() {
    if (field_0x1EE == 0 || mpCpuTexture == nullptr) {
        return;
    }
    Child *child = getChildForFloor(field_0x1ED);
    if (!child->c) {
        return;
    }

    const void *nearEdge = OarcManager::GetInstance()->getData("Common", "dat/mapEdge_near_00.bedge");
    const void *farEdge = OarcManager::GetInstance()->getData("Common", "dat/mapEdge_far_00.bedge");
    mScreenEffect.SetBinaryBlend(farEdge, nearEdge, field_0x12C);
    GXColor color = mScreenEffect.getColor();
    dBgS::GetInstance()->GetMapGradationColor(&color);
    const u8 fondo[4] = {color.r, color.g, color.b, 0};

    Mtx44 projection;
    mVec3_c size = field_0x114;
    size.x *= dGfx_c::getWidth16x9F() / dGfx_c::getWidth4x3F();
    const mVec3_c halfSize = size * 0.5f;
    const mVec3_c center(field_0x108.x - field_0x120.x, 0.0f, field_0x120.z - field_0x108.z);
    const mVec3_c min = center - halfSize;
    C_MTXOrtho(projection, halfSize.z + center.z, min.z, min.x, halfSize.x + center.x, 1.0f, child->b.y);

    mMtx_c view;
    C_MTXLookAt(
        view, mVec3_c(field_0x120.x, child->a.y + child->b.y, field_0x120.z),
        mVec3_c(field_0x1E6.sin(), 0.0f, -field_0x1E6.cos()), mVec3_c(field_0x120.x, child->a.y, field_0x120.z)
    );

    render::Matrix vista;
    __builtin_memcpy(&vista, &view, sizeof(vista));
    if (field_0x1E8 != 0) { // De una época a la otra: la que se va, encima de la que llega
        port::mapa::empieza(vista, projection, fondo);
        drawMap(&view, field_0x1EF == 0);
        port::mapa::aparta();
        port::mapa::empieza(vista, projection, fondo);
        drawMap(&view, field_0x1EF);
        port::mapa::funde(field_0x1E8);
    } else {
        port::mapa::empieza(vista, projection, fondo);
        drawMap(&view, field_0x1EF);
    }
    port::mapa::acaba(3.5f + 4.0f * field_0x12C, {color.r, color.g, color.b, u8(255.0f * field_0x12C)}); // De lejos no hay filo
    field_0x1EE = 0;
}
