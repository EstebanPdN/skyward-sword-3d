#ifndef NW4R_LYT_MATERIAL_H
#define NW4R_LYT_MATERIAL_H
// PORT: what a material does with its colours and images is a look made by the converter (port/pantalla.hpp). The object
// keeps what the game changes while it runs: colours, images, and where these lie.
#include "nw4r/lyt/lyt_animation.h"
#include "nw4r/lyt/lyt_resources.h"
#include "nw4r/lyt/lyt_texMap.h"
#include "nw4r/ut/ut_Color.h"
#include "nw4r/ut/ut_LinkList.h"
#include "port/pantalla.hpp"
#include "rvl/GX.h" // IWYU pragma: export

namespace nw4r {
namespace lyt {

class Material {
public:
    Material(const res::Material *pRes, const ResBlockSet &resBlockSet);

    const TexMap *GetTexMapAry() const {
        return static_cast<const TexMap *>(mpMem);
    }
    TexMap *GetTexMapAry() {
        return static_cast<TexMap *>(mpMem);
    }
    const TexSRT *GetTexSRTAry() const {
        return reinterpret_cast<const TexSRT *>(GetTexMapAry() + mTexMapNum);
    }
    TexSRT *GetTexSRTAry() {
        return reinterpret_cast<TexSRT *>(GetTexMapAry() + mTexMapNum);
    }
    TexMap *GetTexturePtr(u8 idx) {
        return &GetTexMapAry()[idx];
    }
    u8 GetTextureNum() const {
        return mTexMapNum;
    }
    u8 GetTexSRTCap() const {
        return mTexSRTNum;
    }
    void SetTexSRTElement(u32 texSRTIdx, u32 eleIdx, f32 value) {
        ((f32 *)&GetTexSRTAry()[texSRTIdx])[eleIdx] = value;
    }
    void SetTexture(u32 texMapIdx, const TexMap &texMap) {
        GetTexMapAry()[texMapIdx] = texMap;
    }
    // The images that bend others are not in the looks: what little they do is lost at 400 x 240.
    u8 GetIndTexSRTCap() const {
        return 0;
    }
    void SetIndTexSRTElement(u32, u32, f32) {}

    void SetColorElement(u32 colorType, s16 value);
    GXColorS10 GetTevColor(u32 idx) const {
        return mTevCols[idx];
    }
    void SetTevColor(u32 idx, const GXColorS10 &color) {
        mTevCols[idx] = color;
    }
    ut::Color GetTevKColor(u32 idx) const {
        return mTevKCols[idx];
    }
    void SetTevKColor(u32 idx, const ut::Color &color) {
        mTevKCols[idx] = color;
    }

    void SetName(const char *name);
    const char *GetName() const {
        return mName;
    }
    bool IsUserAllocated() const {
        return mbUserAllocated;
    }
    ut::LinkList<AnimationLink, 0> *GetAnimationList() {
        return &mAnimList;
    }
    void AddAnimationLink(AnimationLink *pAnimationLink);

    // Quads with this material, all alike. `basePt` is the upper left corner, `texCoords` and `vtxColors` go upper left,
    // upper right, lower left, lower right; null: none, and white. The colours' alpha is times `alpha`.
    struct Cuadro {
        math::VEC2 basePt;
        Size size;
        const math::VEC2 *texCoords;
    };
    void Draw(const Cuadro *cuadros, u32 num, const ut::Color *vtxColors, u8 alpha) const;

    virtual ~Material();
    virtual void BindAnimation(AnimTransform *pAnimTrans);
    virtual void UnbindAnimation(AnimTransform *pAnimTrans);
    virtual void UnbindAllAnimation();
    virtual void Animate();
    virtual AnimationLink *FindAnimationLink(AnimTransform *pAnimTrans);
    virtual AnimationLink *FindAnimationLink(const AnimResource &animRes);
    virtual void SetAnimationEnable(AnimTransform *pAnimTrans, bool bEnable);
    virtual void SetAnimationEnable(const AnimResource &animRes, bool bEnable);

private:
    ut::LinkList<AnimationLink, 0> mAnimList;
    GXColorS10 mTevCols[3];
    ut::Color mTevKCols[4];
    const port::pantalla::Aspecto *mpAspecto;
    void *mpMem; // The images, then where they lie
    u8 mTexMapNum, mTexSRTNum;
    char mName[MATERIAL_NAME_SIZE + 1];
    bool mbUserAllocated;
};

namespace detail {

Size GetTextureSize(Material *pMaterial, u8 texMapIdx);

} // namespace detail

} // namespace lyt
} // namespace nw4r

#endif
