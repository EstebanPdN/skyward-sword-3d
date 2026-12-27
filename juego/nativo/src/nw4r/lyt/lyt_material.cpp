#include "nw4r/lyt/lyt_material.h"

#include "nw4r/lyt/lyt_layout.h"
#include "port/lapiz.hpp"
#include "string.h"
#include <algorithm>

namespace nw4r {
namespace lyt {
namespace {

using port::pantalla::Aspecto;

struct Giro { // Where an image lies on its quad: s' = ss s + st t + s0
    f32 ss, st, s0, ts, tt, t0;
};

Giro CalcGiro(const TexSRT &srt) { // Turned and sized around the middle of the image
    f32 cosR = 1.0f, sinR = 0.0f;
    if (srt.rotate != 0.0f) {
        cosR = math::CosDeg(srt.rotate);
        sinR = math::SinDeg(srt.rotate);
    }
    const f32 ss = cosR * srt.scale.x, st = -sinR * srt.scale.y, ts = sinR * srt.scale.x, tt = cosR * srt.scale.y;
    return {ss, st, srt.translate.x + 0.5f - 0.5f * (ss + st), ts, tt, srt.translate.y + 0.5f - 0.5f * (ts + tt)};
}

void SetColorComponentValue(ut::Color *pCol, u32 compIdx, s16 value) {
    (&pCol->r)[compIdx % 4] = std::clamp<s16>(value, 0, 0xFF);
}

} // namespace

Material::Material(const res::Material *pRes, const ResBlockSet &resBlockSet) : mAnimList(), mTevKCols() {
    mbUserAllocated = false;
    SetName(pRes->name);
    for (int i = 0; i < 3; i++) {
        mTevCols[i] = pRes->tevCols[i];
    }
    for (int i = 0; i < 4; i++) {
        mTevKCols[i] = pRes->tevKCols[i];
    }
    mpAspecto = detail::ConvertOffsToPtr<Aspecto>(pRes, pRes->aspecto);
    mTexMapNum = pRes->resNum.GetTexMapNum();
    mTexSRTNum = pRes->resNum.GetTexSRTNum();

    mpMem = nullptr;
    if (mTexMapNum == 0 && mTexSRTNum == 0) {
        return;
    }
    mpMem = Layout::AllocMemory(mTexMapNum * sizeof(TexMap) + mTexSRTNum * sizeof(TexSRT));
    if (mpMem == nullptr) {
        mTexMapNum = mTexSRTNum = 0;
        return;
    }
    const res::TexMap *pResTexMap = detail::ConvertOffsToPtr<res::TexMap>(pRes, sizeof(res::Material));
    const res::Texture *textures =
        detail::ConvertOffsToPtr<res::Texture>(resBlockSet.pTextureList, sizeof(res::TextureList));
    for (int i = 0; i < mTexMapNum; i++) {
        TexMap *pTexMap = new (&GetTexMapAry()[i]) TexMap();
        const char *fileName = detail::ConvertOffsToPtr<char>(textures, textures[pResTexMap[i].texIdx].nameStrOffset);
        void *pTplRes = resBlockSet.pResAccessor->GetResource('timg', fileName, nullptr);
        if (pTplRes != nullptr) {
            pTexMap->ReplaceImage((TPLPalette *)pTplRes, 0);
        }
        pTexMap->SetWrapMode(pResTexMap[i].GetWarpModeS(), pResTexMap[i].GetWarpModeT());
    }
    const TexSRT *pResTexSRTs = reinterpret_cast<const TexSRT *>(pResTexMap + mTexMapNum);
    std::copy(pResTexSRTs, pResTexSRTs + mTexSRTNum, GetTexSRTAry());
}

Material::~Material() {
    UnbindAllAnimation();
    if (mpMem) {
        Layout::FreeMemory(mpMem);
        mpMem = nullptr;
    }
}

void Material::SetName(const char *name) {
    strncpy(mName, name, MATERIAL_NAME_SIZE);
    mName[MATERIAL_NAME_SIZE] = '\0';
}

// 0 to 3 the material's own colour, which no layout has; 4 to 15 C0 to C2; 16 to 31 K0 to K3. Red to alpha each.
void Material::SetColorElement(u32 colorType, s16 value) {
    if (colorType >= 16 && colorType < 32) {
        SetColorComponentValue(&mTevKCols[(colorType - 16) / 4], colorType, value);
    } else if (colorType >= 4 && colorType < 16) {
        (&mTevCols[(colorType - 4) / 4].r)[colorType % 4] = value;
    }
}

void Material::Draw(const Cuadro *cuadros, u32 num, const ut::Color *vtxColors, u8 alpha) const {
    const Aspecto &a = *mpAspecto;
    if (alpha == 0 && a.colores & port::pantalla::kSeApaga) {
        return;
    }
    port::lapiz::empieza();

    render::Surface s{};
    s.look = &a.look;
    s.pixel = a.pixel;
    s.channel[0] = s.channel[1] = native::ChannelVertexMaterial;
    // Only the colours that the look reads, so that more surfaces are equal.
    for (int i = 0; i < 3; i++) {
        if (a.colores >> i & 1) {
            memcpy(s.colors.color[i], &mTevCols[i], 8);
        }
    }
    for (int i = 0; i < 4; i++) {
        if (a.colores >> (3 + i) & 1) {
            memcpy(s.colors.konst[i], &mTevKCols[i], 4);
        }
    }
    Giro giro{};
    bool gira = false;
    if (a.movido < mTexSRTNum) {
        giro = CalcGiro(GetTexSRTAry()[a.movido]); // One movement for all: the vertices carry it
        gira = true;
    }
    for (int u = 0; u < 3; u++) {
        if (a.look.unit[u] < mTexMapNum) {
            s.image[u] = port::lapiz::imagen(GetTexMapAry()[a.look.unit[u]].GetImagen());
        }
        if (a.movido == port::pantalla::kCadaUna && a.look.coordinate[u].matrix < mTexSRTNum) {
            const Giro g = CalcGiro(GetTexSRTAry()[a.look.coordinate[u].matrix]);
            if (render::Matrix *m = render::keep<render::Matrix>()) {
                *m = {{{g.ss, g.st, 0, g.s0}, {g.ts, g.tt, 0, g.t0}, {0, 0, 1, 0}}};
                s.texture[u] = m;
            }
        }
    }

    ut::Color color[4];
    for (int i = 0; i < 4; i++) {
        if (vtxColors) {
            color[i] = vtxColors[i];
        }
        color[i].a = color[i].a * alpha / 0xFF;
    }
    static const math::VEC2 kNada[4] = {math::VEC2(0, 0), math::VEC2(0, 0), math::VEC2(0, 0), math::VEC2(0, 0)};
    render::Vertex *v = port::lapiz::cuadros(s, num);
    for (const Cuadro *c = cuadros, *fin = cuadros + num; c != fin; c++) {
        const math::VEC2 *t = c->texCoords ? c->texCoords : kNada;
        const f32 x[2] = {c->basePt.x, c->basePt.x + c->size.width}, y[2] = {c->basePt.y, c->basePt.y - c->size.height};
        for (int k : {0, 1, 3, 2}) { // Around the quad
            f32 cs = t[k].x, ct = t[k].y;
            if (gira) {
                cs = giro.ss * t[k].x + giro.st * t[k].y + giro.s0;
                ct = giro.ts * t[k].x + giro.tt * t[k].y + giro.t0;
            }
            port::lapiz::punto(*v++, x[k & 1], y[k >> 1], cs, ct, &color[k].r);
        }
    }
}

void Material::BindAnimation(AnimTransform *pAnimTrans) {
    pAnimTrans->Bind(this, false);
}

void Material::UnbindAnimation(AnimTransform *pAnimTrans) {
    detail::UnbindAnimationLink(GetAnimationList(), pAnimTrans);
}

void Material::UnbindAllAnimation() {
    UnbindAnimation(nullptr);
}

void Material::Animate() {
    for (ut::LinkList<AnimationLink, 0>::Iterator it = mAnimList.GetBeginIter(); it != mAnimList.GetEndIter(); it++) {
        if (it->IsEnable()) {
            AnimTransform *pAnimTrans = it->GetAnimTransform();
            pAnimTrans->Animate(it->GetIndex(), this);
        }
    }
}

void Material::AddAnimationLink(AnimationLink *pAnimationLink) {
    mAnimList.PushBack(pAnimationLink);
}

AnimationLink *Material::FindAnimationLink(AnimTransform *pAnimTrans) {
    return detail::FindAnimationLink(&mAnimList, pAnimTrans);
}

AnimationLink *Material::FindAnimationLink(const AnimResource &animRes) {
    return detail::FindAnimationLink(&mAnimList, animRes);
}

void Material::SetAnimationEnable(AnimTransform *pAnimTrans, bool bEnable) {
    AnimationLink *pAnimLink = FindAnimationLink(pAnimTrans);
    if (pAnimLink) {
        pAnimLink->SetEnable(bEnable);
    }
}

void Material::SetAnimationEnable(const AnimResource &animRes, bool bEnable) {
    AnimationLink *pAnimLink = FindAnimationLink(animRes);
    if (pAnimLink) {
        pAnimLink->SetEnable(bEnable);
    }
}

namespace detail {

Size GetTextureSize(Material *pMaterial, u8 texMapIdx) {
    if (texMapIdx >= pMaterial->GetTextureNum()) {
        return Size();
    }
    const TexMap &texMap = pMaterial->GetTexMapAry()[texMapIdx];
    return Size(texMap.GetWidth(), texMap.GetHeight());
}

} // namespace detail

} // namespace lyt

} // namespace nw4r
