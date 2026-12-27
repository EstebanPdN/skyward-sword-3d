#ifndef D_UNK_MDL_STUFF_3_H
#define D_UNK_MDL_STUFF_3_H

#include "common.h"
#include "egg/core/eggHeap.h"
#include "egg/gfx/eggCapTexture.h"
#include "egg/gfx/eggPostEffectBlur.h"
#include "m/m3d/m_bline.h"
#include "m/m3d/m_bmdl.h"
#include "m/m3d/m_scnleaf.h"
#include "m/m3d/m_smdl.h"
#include "m/m_color.h"
#include "toBeSorted/tlist.h"

#include <cstddef>

// None of the names in this file are official.

/** Line (rope, whip...) lit by the "LmBGMulti" light map */
class dBlineMat1_c : public m3d::blineMat_c {
public:
    virtual ~dBlineMat1_c() {}
    /* vt 0x20 */ virtual void setupGX(bool bTransparent) override;
    virtual GXColor shade(const port::efecto::Luz &light, const mVec3_c &pos, const mVec3_c &normal, GXColor color) const override;
};

/** Line lit like the characters, with a color for the shadow, the light and the rim */
class dBlineMat2_c : public m3d::blineMat_c {
public:
    dBlineMat2_c() : mSkinColor(0xFF), mAddColor(0xFF) {}
    /* vt 0x20 */ virtual void setupGX(bool bTransparent) override;
    virtual GXColor shade(const port::efecto::Luz &light, const mVec3_c &pos, const mVec3_c &normal, GXColor color) const override;

    void setBaseColor(GXColor color) {
        mBaseColor = color;
    }
    void setSkinColor(GXColor color) {
        mSkinColor = color;
    }

    /* 0x4C */ mColor mBaseColor;
    /* 0x50 */ mColor mSkinColor;
    /* 0x54 */ mColor mAddColor;
};

// Los otros nombres de estas dos clases (d/d_rope_model.h): las tablas virtuales del original, 0x80500BA0 y 0x80500B70, son
// las mismas. Van aquí para que valgan con cualquiera de las dos cabeceras.
typedef dBlineMat1_c dMultiMat_c;
typedef dBlineMat2_c dSkinMat_c;

/**
 * The light of a character's skin. The original draws the model unwrapped, lit by the "LmChaSkin" light map, and adds
 * three blurred and tinted copies of it, which simulates subsurface scattering. It looks the light up with the normals as
 * they are in the vertices (neither the joints nor the camera turn them: nw4r leaves the identity in their place), so each
 * texel always sees the same point of the light map and only what the map holds changes from step to step.
 */
class dMdlCapTexture_c {
public:
    struct Pass {
        /* 0x00 */ GXColor mTint;
        /* 0x04 */ f32 mIntensity;
        /* 0x08 */ f32 mBlur;
    };
    enum { NUM_PASSES = 3 };

    dMdlCapTexture_c(s32 type);
    /* vt 0x08 */ virtual ~dMdlCapTexture_c();

    bool
    create(m3d::smdl_c *mdl, u16 width, u16 height, f32 blur, f32 intensity, EGG::Heap *heap, m3d::bmdl_c *target);
    const GXTexObj &getTexObj() const { // A native::Image: it must not be copied with '='
        return mImage;
    }
    void draw(const Pass *passes);

    static s32 getNumPasses();

    /* 0x04 */ TListNode<dMdlCapTexture_c> mNode;
    u16 *mpTexels; // The point of the light map that each pixel sees
    u32 *mpPixels;
    f32 mIntensity;
    mColor mTevColor;  // In the light
    mColor mBaseColor; // In the shadow
    GXTexObj mImage;
    s32 mType;
};

/** Draws every dMdlCapTexture_c once per frame, before the scene */
class dMdlCapTextureMgr_c {
public:
    typedef TList<dMdlCapTexture_c, offsetof(dMdlCapTexture_c, mNode)> CapList;

    dMdlCapTextureMgr_c();

    static void create();
    static void remove();

    void draw();
    void append(dMdlCapTexture_c *texture);
    void remove(dMdlCapTexture_c *texture);

    static dMdlCapTextureMgr_c *sInstance;

private:
    CapList mList;
};

extern "C" s32 GetTexSize();

#endif
