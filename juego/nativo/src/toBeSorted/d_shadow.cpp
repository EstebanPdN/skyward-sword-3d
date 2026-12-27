#include "d/d_shadow.h"

#include "c/c_math.h"
#include "common.h"
#include "d/a/obj/d_a_obj_base.h"
#include "d/col/bg/d_bg_s.h"
#include "d/col/c/c_m3d_g_pla.h"
#include "d/d_light_env.h"
#include "d/d_player_act.h"
#include "f/f_profile_name.h"
#include "m/m3d/m3d.h"
#include "s/s_Math.h"
#include "toBeSorted/d_shadow_callback.h"
#include "toBeSorted/event_manager.h"

extern "C" bool fn_801BB750(nw4r::math::AABB *aabb, f32 f);
extern "C" void convertToViewSpace__9dScGame_cFRC7mVec3_cR7mVec3_c(const mVec3_c &worldPos, mVec3_c &viewPos);

static cM3dGPla sCameraPlane;
static f32 sFadeStart;
static f32 sFadeEnd;
static f32 sFadeRange;

void dShadowCallback_c::beforeDraw() {
    mBgDraw.open();
}

static inline bool isTwo(u16 p, u16 a, u16 b) {
    bool ret = true;
    if (p != a && p != b) {
        ret = false;
    }
    return ret;
}

static inline bool isThree(u16 p, u16 a, u16 b, u16 c) {
    bool ret = true;
    if (!isTwo(p, a, b) && p != c) {
        ret = false;
    }
    return ret;
}

static inline bool isTwoB(bool p, u16 q, u16 b) {
    bool ret = true;
    if (!p && q != b) {
        ret = false;
    }
    return ret;
}

static inline bool isThreeB(bool p, u16 q, u16 b, u16 c) {
    bool ret = true;
    if (!isTwoB(p, q, b) && q != c) {
        ret = false;
    }
    return ret;
}

static inline bool isBigBoss(dAcObjBase_c *actor, u16 profile) {
    bool ret = false;
    if (actor != nullptr && isThree(profile, fProfile::B_BIGBOSS, fProfile::B_BIGBOSS2, fProfile::B_BIGBOSS3)) {
        ret = true;
    }
    return ret;
}

static inline mVec3_c getCenter(const nw4r::math::AABB &aabb) {
    return (aabb.max + aabb.min) * 0.5f;
}

// NONMATCHING - registros de los bool temporales al comparar perfiles
void dShadowCallback_c::draw(mFrustum_c &frustum, u32 param) {
    dAcObjBase_c *actor = reinterpret_cast<dAcObjBase_c *>(param);
    u16 profile = actor->mProfileName;
    bool isNpcAdr = profile == fProfile::NPC_ADR;
    f32 minDot = isThreeB(isNpcAdr, profile, fProfile::B_NUSI_TENTAKLE, fProfile::B_MG) ? -0.5f : 0.25f;
    f32 heightScale;
    if (isNpcAdr) {
        heightScale = -0.45f;
    } else {
        heightScale = isBigBoss(actor, profile) ? -0.07f : 0.1f;
    }

    mVec3_c pos = actor->getPosition();
    if (actor->mProfileName == fProfile::PLAYER) {
        daPlayerActBase_c *player = static_cast<daPlayerActBase_c *>(actor);
        if (player->checkActionFlags(daPlayerActBase_c::FLG0_HANGING_LEDGE)) {
            pos.y -= 150.0f;
        } else if (player->checkActionFlags(daPlayerActBase_c::FLG0_IN_WATER)) {
            pos.y += -100.0f;
        }
    } else if (actor->mProfileName == fProfile::OBJ_MOVE_LIFT_VOL) {
        mVec3_c center = getCenter(frustum.mBox);
        pos = center;
    }

    mBgDraw.fn_8001B650(frustum, pos, minDot, heightScale);
    mBgDraw.mActorId = actor->mID;
    dBgS::GetInstance()->ShdwDraw(&mBgDraw);
}

static bool fn_8001A920(
    const mMtx_c &mtx, const mSphere_c &sph, ActorLighting &actorLighting, s32 priority, s32 alpha, f32 height,
    u32 *pOutPriority, mVec3_c *pOutDir, f32 *pOutDist, u8 *pOutAlpha
) {
    f32 h = cM::minMaxLimit(height, 0.0f, 50000.0f);

    mVec3_c pos;
    MTXMultVec(mtx, sph.mCenter, pos);
    nw4r::math::AABB aabb(
        mVec3_c(pos.x - sph.getRadius(), pos.y - (h + sph.getRadius()), pos.z - sph.getRadius()),
        mVec3_c(pos.x + sph.getRadius(), pos.y + sph.getRadius(), pos.z + sph.getRadius())
    );
    pos.y -= h;
    if (fn_801BB750(&aabb, sFadeEnd + sph.getRadius())) {
        return false;
    }

    if (priority >= 0) {
        *pOutPriority = priority;
    } else {
        mVec3_c viewPos;
        convertToViewSpace__9dScGame_cFRC7mVec3_cR7mVec3_c(pos, viewPos);
        *pOutPriority = -(viewPos.z + 2.0f * sph.getRadius());
    }

    static mVec3_c sDown(0.0f, -1.0f, 0.0f);

    dLightEnv_c &pllt = dLightEnv_c::GetInstance();
    mVec3_c trans;
    mVec3_c targetDir = actorLighting.mShadowTargetDir;
    mVec3_c influenceDir;
    mVec3_c dir = actorLighting.mShadowDir;
    mVec3_c influencePos;
    mtx.getTranslation(trans);

    f32 ratio, alphaScale;
    ratio = alphaScale = 1.0f;
    f32 influenceRadius = -1.0f;
    s32 fromAbove = 0;
    SHADOW_INFLUENCE *shadow = pllt.shadow_influence(&trans);
    if (shadow != nullptr) {
        influencePos = shadow->mPos;
        influenceRadius = shadow->mRadius;
    }

    LIGHT_INFLUENCE *light = pllt.light_influence(&trans, true);
    if (light != nullptr) {
        if (influenceRadius >= 0.0f) {
            f32 lightDist = light->mPos.distance(pos);
            if (!(influencePos.distance(pos) < lightDist)) {
                influencePos = light->mPos;
                influencePos.y += 110.0f;
                influenceRadius = light->mScale;
            }
        } else {
            influencePos = light->mPos;
            influencePos.y += 110.0f;
            influenceRadius = light->mScale;
        }
    }

    if (influenceRadius >= 0.0f && influencePos.distance(pos) < influenceRadius) {
        pllt.get_vectle_calc(&influencePos, &pos, &influenceDir);
        influenceDir.normalize();
        if (influenceDir.y < 0.0f) {
            targetDir = influenceDir;
            if (!targetDir.normalizeRS()) {
                return false;
            }
            if (targetDir.y > -1.2f) {
                targetDir.y = -1.2f;
            }
            fromAbove = 1;
        }
        f32 t = influencePos.distance(pos) / influenceRadius;
        if (t > 1.0f) {
            t = 1.0f;
        }
        ratio = 1.0f - t * t;
    }

    if (dir.x <= -999999.0f || (EventManager::isInEvent() && EventManager::isCurrentEvent("STB"))) {
        dir = targetDir;
    } else {
        mVec3_c lastPos = actorLighting.mShadowPos;
        if (lastPos.distance(trans) >= 0.1f) {
            if (fromAbove == 1) {
                sLib::addCalc(&dir.x, targetDir.x, 0.5f, 0.15f * ratio, 0.0000001f * ratio);
                sLib::addCalc(&dir.y, targetDir.y, 0.5f, 0.15f * ratio, 0.0000001f * ratio);
                sLib::addCalc(&dir.z, targetDir.z, 0.5f, 0.15f * ratio, 0.0000001f * ratio);
            } else {
                sLib::addCalc(&dir.x, targetDir.x, 0.1f, 0.02f * ratio, 0.0000001f * ratio);
                sLib::addCalc(&dir.y, targetDir.y, 0.1f, 0.02f * ratio, 0.0000001f * ratio);
                sLib::addCalc(&dir.z, targetDir.z, 0.1f, 0.02f, 0.0000001f);
            }
        }
        actorLighting.setShadowPos(trans);
    }

    actorLighting.setShadowDir(dir);

    if (!dir.normalizeRS()) {
        return false;
    }
    if (dir.y >= 0.0f) {
        return false;
    }

    f32 steepness = -dir.y;
    if (dir.y > -0.5f) {
        dir.y = -0.5f;
        dir.normalize();
    }
    if (steepness < 0.5f) {
        steepness = 0.5f;
    }

    f32 unk30 = actorLighting.field_0x30;
    f32 downRatio = 0.01f * h;
    mVec3_c diff = sDown - dir;
    if (unk30 < 0.0f) {
        downRatio = unk30 / -40.0f;
    }
    downRatio = cM::minMaxLimit(downRatio, 0.0f, 1.0f);
    *pOutDir = dir + diff * downRatio;
    pOutDir->normalize();

    f32 offset = sph.mCenter.y + 0.1f * sph.getRadius();
    if (offset > 1500.0f) {
        offset = 1500.0f;
    }
    *pOutDist = h + offset;

    if (alpha >= 0) {
        *pOutAlpha = alpha;
    } else {
        *pOutAlpha = 192.0f * steepness;
    }

    if (*pOutPriority > (u32)sFadeStart) {
        f32 fade = 1.0f - ((f32)*pOutPriority - sFadeStart) / sFadeRange;
        if (fade < 0.0f) {
            fade = 0.0f;
        }
        *pOutAlpha = *pOutAlpha * fade;
    }
    *pOutAlpha = *pOutAlpha * alphaScale;
    return true;
}

bool dShadowCircle_c::drawMdl(
    m3d::smdl_c &mdl, const mSphere_c &sph, ActorLighting &actorLighting, u32 priority, s32 alpha, dAcObjBase_c *pActor,
    f32 height
) {
    dLightEnv_c &pllt = dLightEnv_c::GetInstance();
    mMtx_c mtx;
    mdl.getLocalMtx(mtx);

    u32 outPriority;
    mVec3_c dir;
    f32 dist;
    u8 fade;
    if (!fn_8001A920(mtx, sph, actorLighting, priority, alpha, height, &outPriority, &dir, &dist, &fade)) {
        return false;
    }

    mColor clr;
    clr = pllt.GetCurrentSpf().mActorPalette.mShadowClr;
    if (alpha >= 0) {
        clr.a = alpha;
    }
    f32 shadowDist = dist;
    f32 alphaRatio = fade / 255.0f;
    clr.a = clr.a * alphaRatio;
    return m3d::mShadow_c::GetInstance()->drawMdl(
        this, outPriority, mdl, sph, dir, clr, reinterpret_cast<u32>(pActor), shadowDist
    );
}

// NONMATCHING - registros flotantes del calculo del alfa
bool dShadowCircle_c::drawTexObj(
    const GXTexObj *pTex, const mMtx_c &mtx, const mSphere_c &sph, ActorLighting &actorLighting, u32 priority,
    s32 alpha, s32 red, s32 green, s32 blue, dAcObjBase_c *pActor, f32 height
) {
    dLightEnv_c &pllt = dLightEnv_c::GetInstance();

    u32 outPriority;
    mVec3_c dir;
    f32 dist;
    u8 fade;
    if (!fn_8001A920(mtx, sph, actorLighting, priority, alpha, height, &outPriority, &dir, &dist, &fade)) {
        return false;
    }

    mColor clr;
    if (red < 0) {
        clr = pllt.GetCurrentSpf().mActorPalette.mShadowClr;
    } else {
        clr.r = red;
        clr.g = green;
        clr.b = blue;
    }
    if (alpha >= 0) {
        clr.a = alpha;
    }
    f32 shadowDist = dist;
    f32 alphaRatio = fade / 255.0f;
    clr.a = clr.a * alphaRatio * dLightEnv_c::GetPInstance()->getField_0x38AC();
    dir.set(0.0f, -1.0f, 0.0f);
    return m3d::mShadow_c::GetInstance()->drawTexObj(
        this, outPriority, pTex, mtx, sph, dir, clr, reinterpret_cast<u32>(pActor), shadowDist
    );
}

void dShadowBgDraw_c::fn_8001B400(
    cBgS_ShdwDraw *pDraw, const mVec3_c &a, const mVec3_c &b, const mVec3_c &c, const cM3dGTri &tri
) {
    static_cast<dShadowBgDraw_c *>(pDraw)->fn_8001BA70(a, b, c, tri);
}

void dShadowBgDraw_c::open() {
    port::Ojo ojo;
    port::ojoDe(ojo, m3d::getCurrentCamera());
    mSeen = port::mira(ojo);
    mView = ojo.vista;
    mEye.set(render::eyePlace()[0], render::eyePlace()[1], render::eyePlace()[2]);
    mHasFog = port::nieblaDe(mFog);
}

namespace {

struct Corner {
    f32 x, y, z, s, t;
};

// Quita de un trozo de suelo lo que cae fuera de un borde de la imagen: k 0 s, 1 t.
int cut(const Corner *in, int num, Corner *out, int k, f32 edge, f32 side) {
    int count = 0;
    for (int i = 0; i < num; i++) {
        const Corner &a = in[i];
        const Corner &b = in[i + 1 < num ? i + 1 : 0];
        const f32 da = ((k ? a.t : a.s) - edge) * side, db = ((k ? b.t : b.s) - edge) * side;
        if (da >= 0.0f) {
            out[count++] = a;
        }
        if ((da >= 0.0f) != (db >= 0.0f)) {
            const f32 by = da / (da - db);
            out[count++] = {a.x + (b.x - a.x) * by, a.y + (b.y - a.y) * by, a.z + (b.z - a.z) * by,
                            a.s + (b.s - a.s) * by, a.t + (b.t - a.t) * by};
        }
    }
    return count;
}

} // namespace

// La Wii dibujaba el triángulo entero, casi siempre mucho mayor que la sombra; aquí, solo lo que la sombra tapa.
void dShadowBgDraw_c::paint(const mVec3_c &a, const mVec3_c &b, const mVec3_c &c) const {
    const m3d::mShadowBrush_c &brush = m3d::mShadow_c::GetInstance()->getBrush();
    const f32 low = brush.mEdge, high = 1.0f - low;
    const mVec3_c *point[3] = {&c, &b, &a};
    Corner work[2][8];
    int left = 0, right = 0, up = 0, down = 0;
    for (int i = 0; i < 3; i++) {
        const mVec3_c &p = *point[i];
        const f32(&m)[3][4] = brush.mToImage.m;
        const f32 s = m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3];
        const f32 t = m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3];
        work[0][i] = {p.x, p.y, p.z, s, t};
        left += s < low;
        right += s > high;
        up += t < low;
        down += t > high;
    }
    if (left == 3 || right == 3 || up == 3 || down == 3) {
        return;
    }
    int num = 3, from = 0;
    if (left) num = cut(work[from], num, work[from ^ 1], 0, low, 1.0f), from ^= 1;
    if (right) num = cut(work[from], num, work[from ^ 1], 0, high, -1.0f), from ^= 1;
    if (up) num = cut(work[from], num, work[from ^ 1], 1, low, 1.0f), from ^= 1;
    if (down) num = cut(work[from], num, work[from ^ 1], 1, high, -1.0f), from ^= 1;
    if (num < 3) {
        return;
    }

    const f32(&origin)[3] = render::origin();
    render::Vertex vertex[8];
    for (int i = 0; i < num; i++) {
        const Corner &p = work[from][i];
        render::Vertex &v = vertex[i];
        v.x = p.x - origin[0], v.y = p.y - origin[1], v.z = p.z - origin[2];
        v.s = p.s, v.t = p.t;
        if (brush.mOutline >= 0) {
            const render::Place place = render::inSilhouette(brush.mOutline, p.s, p.t);
            v.s = place.s, v.t = place.t;
        }
        v.color[0] = brush.mTint.r, v.color[1] = brush.mTint.g, v.color[2] = brush.mTint.b, v.color[3] = brush.mTint.a;
        if (mHasFog) { // En la niebla las sombras toman su color
            const f32 fog = mFog.a(-(mView.m[2][0] * p.x + mView.m[2][1] * p.y + mView.m[2][2] * p.z + mView.m[2][3]));
            for (int k = 0; k < 3; k++) v.color[k] = u8(v.color[k] + (mFog.color[k] - v.color[k]) * fog);
        }
    }
    // En abanico, de cuatro en cuatro esquinas; el último puede quedarse en triángulo.
    const int quads = (num - 1) / 2;
    render::Vertex *out = render::quads<render::Vertex>(brush.mpSurface, render::world(), quads);
    for (int i = 0; i < quads; i++, out += 4) {
        out[0] = vertex[0];
        out[1] = vertex[2 * i + 1];
        out[2] = vertex[2 * i + 2];
        out[3] = vertex[2 * i + 3 < num ? 2 * i + 3 : 2 * i + 2];
    }
}

static inline mVec3_c getSize(const nw4r::math::AABB &aabb) {
    return aabb.max - aabb.min;
}

// NONMATCHING - solo registros flotantes en el centro de la caja
void dShadowBgDraw_c::fn_8001B650(mFrustum_c &frustum, mVec3_c &pos, f32 minDot, f32 heightScale) {
    mFrustum = frustum;
    mPosition = pos;
    mMinDot = minDot;
    mVec3_c min;
    mVec3_c ref;
    mVec3_c size = getSize(mFrustum.mBox);
    f32 radius = EGG::Math<f32>::sqrt(size.x * size.x + size.z * size.z);

    mDirection.set(mFrustum.mView(2, 0), mFrustum.mView(2, 1), mFrustum.mView(2, 2));
    mDirectionXZ = mDirection;

    nw4r::math::AABB &aabb = mFrustum.mBox;
    f32 drop = radius * heightScale;
    mVec3_c center = getCenter(aabb);
    f32 near = mFrustum.mNear;
    f32 far = mFrustum.mFar;
    min.set(
        mFrustum.mBox.min.x, center.y + (far - near) - drop, mFrustum.mBox.min.z
    );
    Set(min, static_cast<mVec3_c &>(aabb.max));

    f32 step = 0.016f * radius;
    mMaxGroundY = pos.y + 8.0f * step;
    f32 squared = step * step;
    mMinWallY = pos.y - 0.5f * squared;

    ref = pos;
    if (mDirectionXZ.squareMagXZ() > 0.1f) {
        mDirectionXZ.y = 0.0f;
        mDirectionXZ.normalize();
        ref.y += 0.08f * radius;
    } else {
        ref.y = mMaxGroundY;
    }

    f32 margin = 0.0012f * radius;
    margin *= margin;
    margin *= margin;
    margin *= margin;
    margin *= margin;
    mGroundOffset = 0.8f * radius;
    mMaxDirection = margin + VEC3Dot(mDirection, ref);
    mMaxDirectionXZ = margin + VEC3Dot(mDirectionXZ, ref);
    SetCallback(fn_8001B400);
    SetP(&sCameraPlane);
}

bool dShadowBgDraw_c::fn_8001BA70(const mVec3_c &a, const mVec3_c &b, const mVec3_c &c, const cM3dGTri &tri) {
    if (!mSeen) {
        return false;
    }
    f32 minY = -0.5f;
    if (tri.mNormal.y < minY) {
        return true;
    }
    // De espaldas al ojo
    if (VEC3Dot(tri.mNormal, mEye) + tri.mD < 0.0f) {
        return true;
    }
    if (VEC3Dot(tri.mNormal, mDirection) < mMinDot) {
        return true;
    }

    f32 offset = 0.0f;
    if (tri.mNormal.y > 0.64f) {
        f32 d = tri.mD;
        f32 dist = VEC3Dot(tri.mNormal, mPosition);
        if (dist + d < -50.0f) {
            if (a.y > mMaxGroundY || b.y > mMaxGroundY || c.y > mMaxGroundY) {
                return true;
            }
        } else {
            offset = mGroundOffset;
        }
    } else if (nw4r::math::FAbs(tri.mNormal.y) < 0.1f) {
        if (a.y < mMinWallY && b.y < mMinWallY && c.y < mMinWallY) {
            return true;
        }
        f32 d = tri.mD;
        f32 dist = VEC3Dot(tri.mNormal, mPosition);
        if (dist + d < -80.0f) {
            return true;
        }
    }

    f32 d = VEC3Dot(mDirection, a) - offset;
    if (d > mMaxDirection && VEC3Dot(mDirection, b) > mMaxDirection && VEC3Dot(mDirection, c) > mMaxDirection) {
        return true;
    }
    if (VEC3Dot(mDirectionXZ, a) - offset > mMaxDirectionXZ && VEC3Dot(mDirectionXZ, b) > mMaxDirectionXZ &&
        VEC3Dot(mDirectionXZ, c) > mMaxDirectionXZ) {
        return true;
    }

    paint(a, b, c);
    return true;
}

void dShadowBgDraw_c::fn_8001BD50() {
    static mVec3_c sPoint(0.0f, 0.0f, -30.0f);
    static mVec3_c sNormal(0.0f, 0.0f, -1.0f);

    mMtx_c mtx;
    m3d::getCurrentCamera().GetCameraMtx(mtx);
    MTXInverse(mtx, mtx);
    mVec3_c point;
    mVec3_c normal;
    MTXMultVec(mtx, sPoint, point);
    MTXMultVecSR(mtx, sNormal, normal);
    sCameraPlane.SetupNP(normal, point);
}

extern "C" void fn_8001BE60(f32 start, f32 end) {
    sFadeStart = start;
    sFadeEnd = end;
    sFadeRange = end - start;
}

void dShadowCallback_c::afterDraw() {}
