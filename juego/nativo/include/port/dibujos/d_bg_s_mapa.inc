// Los colores del suelo en el mapa: por la altura (dBgS::SetupMapMaterial) o como agua que corre (SetupScrollMaterial).
#include "port/mapa.hpp"

void dBgS::SetupMapGX(mMtx_c *) {
    f32 high = 0.0f;
    f32 low = -10000.0f;
    if (mMapGradation.mHasDifferingGrad) {
        high = mMapGradation.mGradHigh;
        low = mMapGradation.mGradLow;
    } else if (dStage_c::GetInstance() != nullptr) {
        fn_801B45C0(dStage_c::GetInstance(), &high, &low);
    }
    port::mapa::altura(low, high);
}

bool dBgS::SetupMapMaterial(int matIdx, bool bColor, s32 roomId) {
    if (spSolidMatTex[matIdx] == nullptr) {
        return false;
    }
    u8 alpha = 0xFF;
    if (GetMapAccessor() != nullptr) {
        alpha = dLytMap_c::GetInstance()->getRoomAlpha(roomId);
    }
    if (alpha == 0) {
        return false;
    }
    const bool trial = dScGame_c::currentSpawnInfo.getTrial() == SpawnInfo::TRIAL;
    if (!bColor || (matIdx == 0x1E && trial)) {
        port::mapa::sombra(clampMapColor((int)(135 * (alpha / 255.0f))));
    } else {
        port::mapa::suelo(spSolidMatTex[matIdx], alpha, trial);
    }
    return true;
}

void dBgS::SetupScrollGX() {}

bool dBgS::SetupScrollMaterial(int matIdx, s32 roomId, bool bColor) {
    const MapSrollText_t &scroll =
        static_cast<const MapSrollText_t *>(OarcManager::GetInstance()->getData(common_folder, MAP_SCROLL_TEX_FILE))[matIdx];
    u8 alpha = 0xFF;
    if (GetMapAccessor() != nullptr) {
        alpha = dLytMap_c::GetInstance()->getRoomAlpha(roomId);
    }
    if (alpha == 0) {
        return false;
    }
    if (!bColor) {
        port::mapa::sombra(clampMapColor((int)(135.0f * (alpha / 255.0f))));
        return true;
    }
    // Una vuelta entera de cada capa no cambia nada: basta lo que lleva de esta
    const f32 rate = (f32)field_0x3864[matIdx] / (f32)scroll.mScrollPeriod;
    const f32 size0 = scroll.mSize, size1 = scroll.mSize * scroll.mScale;
    const port::mapa::Capa capas[2] = {{size0, -size0 * rate, size0 * rate}, {size1, size1 * rate, size1 * rate}};

    const mAng ang((s16)(65535.0f / scroll.mBlinkPeriod * field_0x3878[matIdx]));
    const int half = scroll.mBlinkAmplitude / 2;
    const u8 bright = clampMapColor((int)((255.0f - half) + half * nw4r::math::SinIdx(ang)));
    const GXColor &a = scroll.mColor0, &b = scroll.mColor1;
    port::mapa::agua(spScrollMapTex[matIdx], capas, {a.r, a.g, a.b, a.a}, {b.r, b.g, b.b, b.a}, {bright, bright, bright, alpha});
    return true;
}

bool dBgS::ConfigureMapTexture(EGG::Heap *) {
    return true; // La mezcla por alturas la hace la imagen de port::mapa
}
