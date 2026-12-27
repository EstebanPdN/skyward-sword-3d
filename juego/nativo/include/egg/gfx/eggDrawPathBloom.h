#ifndef EGG_DRAW_PATH_BLOOM_H
#define EGG_DRAW_PATH_BLOOM_H

#include "egg/gfx/eggDrawPathBase.h"
#include "egg/prim/eggBinary.h"
#include "rvl/GX/GXTypes.h"

namespace EGG {

class DrawPathBloom : public DrawPathBase, public IBinary<DrawPathBloom> {
public:
    enum BloomFlag {
        FLAG_THIRD_PASS = 0x1,    ///< Adds a second, wider blur at a quarter of the size
        FLAG_HALF_SIZE = 0x4,     ///< Works at 1/2 instead of 1/4 of the screen
        FLAG_COPY_FILTER = 0x8,   ///< Uses the vertical filter of the framebuffer copies
        FLAG_IGNORE_ALPHA = 0x10, ///< Forces the alpha of the threshold color to 0
        FLAG_USE_Z24 = 0x20,      ///< Draws the blur without alpha in the framebuffer
        FLAG_BLUR_TWICE = 0x40,   ///< Repeats the wide blur
    };

    // Size 0x20
    struct BlurParam {
        /* 0x00 */ f32 mRadius;
        /* 0x04 */ f32 mIntensity;
        /* 0x08 */ u8 mCopyFilter;
        /* 0x09 */ u8 _0x09[0x20 - 0x09];
    };

    // Size 0x94
    struct BinData {
        /* 0x00 */ f32 mThreshold;
        /* 0x04 */ GXColor mThresholdColor;
        /* 0x08 */ GXColor mColor;
        /* 0x0C */ u16 mFlags;
        /* 0x0E */ u16 field_0x0E;
        // Three members and not an array: the copies of the structure depend on it
        /* 0x10 */ BlurParam mBlurParam0;
        /* 0x30 */ BlurParam mBlurParam1;
        /* 0x50 */ BlurParam mBlurParam2;
        /* 0x70 */ u8 mBlendType;
        /* 0x71 */ u8 mNumStages;
        /* 0x72 */ u8 mCopyFilter;
        /* 0x73 */ u8 _0x73[0x8C - 0x73];
        /* 0x8C */ f32 field_0x8C;
        /* 0x90 */ f32 field_0x90;
    };

public:
    DrawPathBloom();
    virtual ~DrawPathBloom();

    virtual u16 getNumStep() const override {
        return 3;
    }

    virtual void internalResetForDraw() override;
    virtual void internalDraw(u16) override;

    virtual void SetBinaryInner(const Bin &) override;
    virtual void GetBinaryInner(Bin *) const override;
    virtual void SetBinaryInner(const Bin &, const Bin &, f32) override;

    const BinData &getData() const {
        return mData;
    }
    void setData(const BinData &data) {
        mData = data;
    }
    void onField_0x1C(u8 flag) {
        field_0x01C |= flag;
    }

private:
    /* 0x01C */ u8 field_0x01C;
    BinData mData;
};

} // namespace EGG

#endif
