#ifndef D_SHADOW_CALLBACK_H
#define D_SHADOW_CALLBACK_H

#include "common.h"
#include "d/col/c/c_bg_s_shdw_draw.h"
#include "d/col/c/c_m3d_g_tri.h"
#include "m/m3d/m_shadow.h"
#include "m/m_frustum.h"
#include "m/m_vec.h"
#include "port/ojo.hpp"

/**
 * Takes the collision triangles below an actor and draws on each the part of the shadow that falls on it.
 * Unofficial name.
 */
class dShadowBgDraw_c : public cBgS_ShdwDraw {
public:
    dShadowBgDraw_c() : mSeen(false), mHasFog(false) {}
    virtual ~dShadowBgDraw_c() {}

    /// Looks through the camera of the scene. All shadows are drawn together.
    void open();
    /// Paints the part of the current shadow (mShadow_c::getBrush) that falls on a triangle.
    void paint(const mVec3_c &a, const mVec3_c &b, const mVec3_c &c) const;
    /// Sets up the volume and culling limits for the next shadow.
    void fn_8001B650(mFrustum_c &frustum, mVec3_c &pos, f32 minDot, f32 heightScale);
    /// Culls a collision triangle, then draws it.
    bool fn_8001BA70(const mVec3_c &a, const mVec3_c &b, const mVec3_c &c, const cM3dGTri &tri);

    /// Triangle callback for the collision manager.
    static void fn_8001B400(
        cBgS_ShdwDraw *pDraw, const mVec3_c &a, const mVec3_c &b, const mVec3_c &c, const cM3dGTri &tri
    );
    /// Updates the plane used to discard triangles behind the camera.
    static void fn_8001BD50();

private:
    render::Matrix mView;  // De la escena
    mVec3_c mEye;
    port::Niebla mFog;
    bool mSeen, mHasFog;
    /* 0x058 */ mFrustum_c mFrustum;
    /* 0x148 */ mVec3_c mPosition;
    /* 0x154 */ mVec3_c mDirection;
    /* 0x160 */ mVec3_c mDirectionXZ;
    /* 0x16C */ f32 mMaxDirection;
    /* 0x170 */ f32 mMaxDirectionXZ;
    /* 0x174 */ f32 mGroundOffset;
    /* 0x178 */ f32 mMinDot;
    /* 0x17C */ f32 mMaxGroundY;
    /* 0x180 */ f32 mMinWallY;
};

/**
 * Draws shadows on top of the stage geometry, using the collision instead of the model.
 * Owned by the stage manager.
 */
class dShadowCallback_c : public m3d::mShadowCallback_c {
public:
    virtual ~dShadowCallback_c() {}
    virtual void beforeDraw() override;
    virtual void draw(mFrustum_c &frustum, u32 param) override;
    virtual void afterDraw() override;

private:
    /* 0x04 */ dShadowBgDraw_c mBgDraw;
};

#endif
