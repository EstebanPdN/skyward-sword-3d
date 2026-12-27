#include "d/t/d_t_weather.h"

#include "c/c_math.h"
#include "common.h"
#include "d/a/d_a_player.h"
#include "d/a/obj/d_a_obj_base.h"
#include "d/d_camera.h"
#include "d/d_gfx.h"
#include "d/d_light_env.h"
#include "d/d_player_act.h"
#include "d/d_sc_game.h"
#include "d/flag/dungeonflag_manager.h"
#include "d/flag/storyflag_manager.h"
#include "egg/gfx/eggDrawGX.h"
#include "egg/gfx/eggLightManager.h"
#include "egg/gfx/eggTexture.h"
#include "egg/math/eggMatrix.h"
#include "m/m3d/m3d.h"
#include "m/m3d/m_scnleaf.h"
#include "m/m_color.h"
#include "m/m_mtx.h"
#include "m/m_vec.h"
#include "nw4r/g3d/g3d_scnobj.h"
#include "nw4r/math/math_types.h"
#include "port/efecto.hpp"
#include "rvl/GX/GXTypes.h"
#include "rvl/MTX/mtx.h"
#include "rvl/MTX/mtxvec.h"
#include "s/s_Math.h"
#include "toBeSorted/d_d3d.h"
#include "toBeSorted/minigame_mgr.h"

#include <cmath>

static inline void transformVec(const EGG::Matrix34f &mtx, const mVec3_c &in, mVec3_c &out) {
    MTXMultVec(*mtx, in, out);
}

namespace {

using namespace port::efecto;
using mano::DepthTested;
using mano::DepthWritten;
using mano::NoDepth;

// La luna: su dibujo, recortado por la forma de la fase, que lleva otra imagen.
constexpr native::Look kFase = mano::look(
    {{mano::times(mano::Raster, mano::Image0), mano::times(mano::Raster, mano::Image0)},
     {mano::keep(mano::Before), mano::times(mano::Before, mano::Image1)}}
);

// Con qué se dibujan los cuadros de una imagen; nulo: no se vería nada. Pone la cámara de la escena.
const render::Surface *con(
    const EGG::ResTIMG *bti, const native::Look &look, const native::PixelState &pixel, GXColor segundo = {0, 0, 0, 0}
) {
    const native::Image *i = imagen(bti);
    return i && escena() ? superficie(look, pixel, i, segundo) : nullptr;
}
void pon(const render::Surface *s, const nw4r::math::MTX34 &m, GXColor color, f32 veces = 1.0f) {
    if (s) {
        cuadro(s, m, color, veces);
    }
}

} // namespace

SPECIAL_ACTOR_PROFILE(WEATHER_TAG, dWeatherTag_c, fProfile::WEATHER_TAG, 0xC, 0x0, 0x104);

STATE_DEFINE(dWeatherTag_c, Wait);

bool dWeatherTag_c::spawnWeatherTag() {
    dAcObjBase_c::createStageActor(fProfile::WEATHER_TAG, -1, 0, nullptr, nullptr, nullptr, -1);
    return sInstance != nullptr;
}

dWeatherTag_c *dWeatherTag_c::GetInstance() {
    return sInstance;
}

bool noWeatherInThunderheadLocation(bool clouds) {
    bool ret = false;

    dCamera_c *cam = dScGame_c::getCamera();
    mVec3_c v1(-167647.0f, 0.0f, -51135.0f); // Bug Rock

    if (cam == nullptr) {
        return false;
    }

    if (cam->getPosition().y < 18150.0f && cam->getPosition().y > 17150.0f) {
        v1.y = cam->getPosition().y;
        if (cam->getPosition().y < 17600.0f) {
            if (cam->getPosition().distance(v1) < 1675.0f &&
                dAcPy_c::GetLinkM()->getPosition().distance(v1) < 1675.0f) {
                ret = true;
            }
        } else {
            if (cam->getPosition().distance(v1) < 1400.0f &&
                dAcPy_c::GetLinkM()->getPosition().distance(v1) < 1400.0f) {
                ret = true;
            }
            if (cam->getPosition().x < -167519.0f && cam->getPosition().z > -167773.0f &&
                cam->getPosition().z < -49474.0f && cam->getPosition().z > -50000.0f) {
                ret = true;
            }
        }
    }

    if (!clouds) {
        mVec3_c v2(-169205.0f, 18248.0f, -49903.0f); // Bug Haven Island
        if (cam->getPosition().distance(v2) < 440.0f) {
            ret = true;
        }
        mVec3_c v3(-159762.0f, 20212.0f, -83040.0f); // Mogma Mitts Island
        if (cam->getPosition().distance(v3) < 740.0f) {
            ret = true;
        }
        mVec3_c v4(-161799.0f, 19959.0f, -83324.0f); // Mogma Mitts Island
        if (cam->getPosition().distance(v4) < 670.0f) {
            ret = true;
        }
        mVec3_c v5(-165637.0f, 17352.0f, -50186.0f); // Bug Haven Island
        if (cam->getPosition().distance(v5) < 400.0f) {
            ret = true;
        }
        mVec3_c v6(-100492.0f, 16337.0f, -121497.0f); // East Island
        if (cam->getPosition().distance(v6) < 350.0f) {
            ret = true;
        }
        mVec3_c v7(-99270.0f, 17292.0f, -122033.0f); // East Island
        if (cam->getPosition().distance(v7) < 350.0f) {
            ret = true;
        }
    }

    return ret;
}

bool isAirborne() {
    bool ret = false;
    if (dAcPy_c::GetLinkM()->getRidingActorType() == daPlayerActBase_c::RIDING_LOFTWING ||
        dAcPy_c::GetLinkM()->checkCurrentAction(19 /* FREE_FALL */) ||
        dAcPy_c::GetLinkM()->checkCurrentAction(122 /* USING_SAILCLOTH */) ||
        dAcPy_c::GetLinkM()->didDiveSky_andNotOther()) {
        ret = true;
    }
    return ret;
}

bool isInTentalusBossRoomAfterDefeat() {
    bool ret = false;
    if (dScGame_c::isCurrentStage("B301") && DungeonflagManager::sInstance->getCounterOrFlag(3, 8) &&
        !MinigameManager::GetInstance()->checkInBossRush()) {
        ret = true;
    }
    return ret;
}

bool dWeatherTag_c::createHeap() {
    u32 dummy1 = 0;
    if (!mRain.create(&mAllocator, &dummy1)) {
        return true;
    }
    mRain.setRes(dAcObjBase_c::getOarcFile("Common", "tex/WK2H_Raindrop00.bti"));

    u32 dummy2 = 0;
    if (!mMoya.create(&mAllocator, &dummy2)) {
        return true;
    }
    mMoya.setRes(dAcObjBase_c::getOarcFile("Common", "tex/WK2_moya.bti"));

    u32 dummy3 = 0;
    if (!mNearCloud.create(&mAllocator, &dummy3)) {
        return true;
    }
    mNearCloud.setRes(dAcObjBase_c::getOarcFile("Common", "tex/Cloud00.bti"));

    u32 dummy4 = 0;
    if (!mLightning.create(&mAllocator, &dummy4)) {
        return true;
    }

    u32 dummy5 = 0;
    if (!mSunFlareStars.create(&mAllocator, &dummy5)) {
        return true;
    }
    mSunFlareStars.setResLensFlare1(dAcObjBase_c::getOarcFile("Common", "tex/vr_lenzf_tex.bti"));
    mSunFlareStars.setResRing(dAcObjBase_c::getOarcFile("Common", "tex/txa_ring_a_32hafe.bti"));
    mSunFlareStars.setResLensFlare2(dAcObjBase_c::getOarcFile("Common", "tex/vr_lenzf_tex.bti"));
    mSunFlareStars.setResStar(dAcObjBase_c::getOarcFile("Common", "tex/star.bti"));

    u32 dummy6 = 0;
    if (!mMoon.create(&mAllocator, &dummy6)) {
        return true;
    }
    mMoon.doCreate();

    u32 dummy7 = 0;
    if (!mClouds.create(&mAllocator, &dummy7)) {
        return true;
    }
    mClouds.doCreate();

    return true;
}

int dWeatherTag_c::create() {
    CREATE_ALLOCATOR(dWeatherTag_c);

    mMoya.setPriorityDraw(0, 0x8E);
    mMoya.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);

    mRain.setPriorityDraw(0, 0x8E);
    mRain.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);

    mNearCloud.setPriorityDraw(0, 0x8E);
    mNearCloud.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);

    mLightning.setPriorityDraw(0, 0x8E);
    mLightning.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);

    mSunFlareStars.setPriorityDraw(0x5, 0x8E);

    mMoon.setPriorityDraw(0x5, 0);
    mMoon.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, true);

    if (dScGame_c::isCurrentStage("F023")) {
        mClouds.setPriorityDraw(0, 0x3);
        mClouds.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);
    } else if (dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F020")) {
        mClouds.setPriorityDraw(0, 0x85);
        mClouds.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);
    } else {
        mClouds.setPriorityDraw(0x6, 0);
        mClouds.setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, true);
    }

    mStateMgr.changeState(StateID_Wait);

    mNearCloud.setField_0xF5(0);
    mSunFlareStars.setField_0x1C0(0);
    field_0x4288 = mVec3_c(0.0f, 0.0f, 0.0f);
    field_0x4294 = mVec3_c(0.0f, 0.0f, 0.0f);

    if (dScGame_c::isCurrentStage("F300") || dScGame_c::isCurrentStage("F301") || dScGame_c::isCurrentStage("F301_4") ||
        ((dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F020") || dScGame_c::isCurrentStage("F023") ||
          dScGame_c::isCurrentStage("B400")) &&
         !dScGame_c::currentSpawnInfo.isNight())) {
        mNearCloud.setField_0xF5(1);
    }

    mClouds.setField_0x2DD9(0);
    if (dScGame_c::isCurrentStage("B100_1") || dScGame_c::isCurrentStage("B301") || dScGame_c::isCurrentStage("B400") ||
        dScGame_c::isCurrentStage("D000") || dScGame_c::isCurrentStage("D201_1") || dScGame_c::isCurrentStage("D301") ||
        dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F002r") || dScGame_c::isCurrentStage("F020") ||
        dScGame_c::isCurrentStage("F021") || dScGame_c::isCurrentStage("F023") || dScGame_c::isCurrentStage("F100") ||
        dScGame_c::isCurrentStage("F101") || dScGame_c::isCurrentStage("F102") || dScGame_c::isCurrentStage("F102_1") ||
        dScGame_c::isCurrentStage("F200") || dScGame_c::isCurrentStage("F201_3") ||
        dScGame_c::isCurrentStage("F201_4") || dScGame_c::isCurrentStage("F202") || dScGame_c::isCurrentStage("F300") ||
        dScGame_c::isCurrentStage("F300_1") || dScGame_c::isCurrentStage("F300_4") ||
        dScGame_c::isCurrentStage("F301") || dScGame_c::isCurrentStage("F301_1") ||
        dScGame_c::isCurrentStage("F301_3") || dScGame_c::isCurrentStage("F301_4") ||
        dScGame_c::isCurrentStage("F301_6") || dScGame_c::isCurrentStage("F302") || dScGame_c::isCurrentStage("F400") ||
        dScGame_c::isCurrentStage("F403") || dScGame_c::isCurrentStage("F406") || dScGame_c::isCurrentStage("S000") ||
        dScGame_c::isCurrentStage("S200") || dScGame_c::isCurrentStage("S300")) {
        mSunFlareStars.setField_0x1C0(1);
        mClouds.setField_0x2DD9(1);
    } else if (dScGame_c::isCurrentStage("F103")) {
        mSunFlareStars.setField_0x1C0(1);
    }

    if (dScGame_c::isCurrentStage("B301") || dScGame_c::isCurrentStage("F023") || dScGame_c::isCurrentStage("B400")) {
        mRain.setField_0x31(1);
    }

    return SUCCEEDED;
}

int dWeatherTag_c::doDelete() {
    return SUCCEEDED;
}

int dWeatherTag_c::actorExecuteInEvent() {
    mStateMgr.executeState();
    return SUCCEEDED;
}

int dWeatherTag_c::actorExecute() {
    mStateMgr.executeState();
    return SUCCEEDED;
}

int dWeatherTag_c::draw() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    if (GetInstance() == nullptr) {
        return NOT_READY;
    }

    if (dAcPy_c::GetLinkM()->checkActionFlagsCont(0x400000)) {
        return SUCCEEDED;
    }

    if (!env.getField_0x5D59(9)) {
        mClouds.entry();
    }
    mMoya.entry();
    mRain.entry();
    mNearCloud.entry();
    mLightning.entry();
    if (!env.getField_0x5D59(9)) {
        mSunFlareStars.entry();
        mMoon.entry();
    }
    return SUCCEEDED;
}

void dWeatherTag_c::rain_c::calc() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();

    if (cam != nullptr && field_0x31) {
        mRainIntensity = 400;
        env.setField_0x38E1(0);
        if (!isInTentalusBossRoomAfterDefeat()) {
            if (dScGame_c::isCurrentStage("F023")) {
                if (StoryflagManager::sInstance->getCounterOrFlag(STORYFLAG_LEVIAS_FIGHT_DEFEATED)) {
                    // No rain in Thunderhead after Levias is defeated
                    return;
                }
                if (env.getSpfSetting().mIdxStart == 0 && env.getSpfSetting().mIdxEnd == 1) {
                    mRainIntensity = env.getSpfSetting().mRatio * 400.0f;
                }
                if (noWeatherInThunderheadLocation(false) == true) {
                    mRainIntensity = -1;
                }
            } else if (dScGame_c::isCurrentStage("B400")) {
                if (DungeonflagManager::sInstance->getCounterOrFlag(3, 8)) {
                    // No rain in Demise Sanctuary after Demise is defeated
                    return;
                }

                if (env.getField_0x38E0() == 0) {
                    return;
                }
            }

            if (field_0x30 == 0) {
                if (!dScGame_c::isCurrentStage("B400")) {
                    field_0x28 = 1.0f;
                }
                field_0x30 = 1;
            }
            env.setField_0x38E1(1);
        }
    }
}

void dWeatherTag_c::rain_c::drawXlu() {
    // NONMATCHING - env and cam use each other's register, offset of getCounterOrFlag isn't masked in the original

    u32 i1 = 10;
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    u8 alpha;
    bool noRainSplashes = false;

    // #FFFFFF
    mColor col(0xFF, 0xFF, 0xFF, 0x28);

    EGG::Matrix34f cameraMtx(
        EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
        EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
        EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
        EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
    );

    mVec3_c camPos = cam->getPosition();
    mVec3_c camTgt = cam->getTarget();
    mVec3_c viewPos;
    mVec3_c camDir;
    mVec3_c offset(0.0f, 220.0f, 0.0f);

    f32 camSpeed = mPrevCamPos.distance(camPos);
    mPrevCamPos = camPos;

    if (field_0x31 && (cam == nullptr || !cam->isUnderwater())) {
        env.get_vectle_calc(&camPos, &camTgt, &camDir);
        camDir.normalize();
        if (dScGame_c::isCurrentStage("B301")) {
            if (isInTentalusBossRoomAfterDefeat()) {
                return;
            }
            i1 = 8;
        } else if (dScGame_c::isCurrentStage("F023")) {
            if (StoryflagManager::sInstance->getCounterOrFlag(STORYFLAG_LEVIAS_FIGHT_DEFEATED)) {
                return;
            }
            if (noWeatherInThunderheadLocation(false) == true) {
                noRainSplashes = true;
                i1 = 8;
            }
        } else if (dScGame_c::isCurrentStage("B400")) {
            const DungeonflagManager *mgr = DungeonflagManager::sInstance;
            if (mgr->getCounterOrFlag(3, 8)) {
                return;
            }
            if (env.getField_0x38E0() == 0) {
                return;
            }

            sLib::chase(&field_0x28, 1.0f, 0.0025f);
            i1 = 8;
        }

        f32 speed = camSpeed / 100.0f;
        if (speed > 1.0f) {
            speed = 1.0f;
        }

        f32 f2 = 1.0f - speed * 0.9f;
        alpha = i1 * field_0x28;

        if (mRainIntensity != 0) {
            if (!noRainSplashes) {
                const render::Surface *drop = con(mpTexture, kImagen, suma(kDetras));
                f32 f = 0.0f;
                if (camDir.y > 0.0f) {
                    if (camDir.y < 0.5f) {
                        f = 1.0f - camDir.y / 0.5f;
                    } else {
                        f = 0.0f;
                    }
                } else {
                    f = 1.0f;
                }
                col.a = col.a * f;
                f32 scale = 80.0f;
                mVec3_c rayTgt(
                    camPos.x + camDir.x * 5000.0f, camPos.y + camDir.y * 4000.0f, camPos.z + camDir.z * 5000.0f
                );

                for (int i = 0; i < mRainIntensity >> 1; i++) {
                    mVec3_c tmp;
                    tmp.x = cM::rndFX(3000.0f) + rayTgt.x;
                    tmp.y = cM::rndFX(3000.0f) + rayTgt.y;
                    tmp.z = cM::rndFX(3000.0f) + rayTgt.z;
                    MTXMultVec(*cameraMtx, tmp, viewPos);
                    mMtx_c mtx2;
                    mtx2.transS(viewPos);
                    mtx2.scaleM(scale, scale, scale);
                    pon(drop, mtx2, col);
                }
            }
            const bool seen = escena();
            if (mRainIntensity > 0) {
                const render::Surface *streak = superficie(kColor, mezcla(NoDepth));
                for (int i = 0; i <= mRainIntensity; i++) {
                    EGG::Vector3f line[2];
                    line[0].x = camPos.x + camDir.x * 1000.0f + cM::rndFX(900.0f);
                    line[0].y = camPos.y + camDir.y * 1000.0f + cM::rndFX(900.0f);
                    line[0].z = camPos.z + camDir.z * 1000.0f + cM::rndFX(900.0f);
                    line[1].x = line[0].x + f2 * (cM::rndFX(10.0f) + offset.x);
                    line[1].y = line[0].y + offset.y * f2;
                    line[1].z = line[0].z + f2 * (cM::rndFX(10.0f) + offset.z);

                    mVec3_c pos;
                    pos.x = line[0].x;
                    pos.y = line[0].y;
                    pos.z = line[0].z;
                    if (pos.distance(camPos) < 100.0f) {
                        continue;
                    }
                    pos.x = line[1].x;
                    pos.y = line[1].y;
                    pos.z = line[1].z;
                    if (pos.distance(camPos) < 100.0f) {
                        continue;
                    }
                    // #B5D7FF
                    if (seen) {
                        linea(streak, line[0], line[1], 6.0f, mColor(0xB5, 0xD7, 0xFF, alpha));
                    }
                }
            } else {
                const render::Surface *streak = superficie(kColor, mezcla(DepthTested));
                for (int i = 0; i <= 100; i++) {
                    mVec3_c line[2];
                    line[0].x = cM::rndFX(150.0f) + -167642.0f;
                    line[0].y = cM::rndF(-1000.0f) + 18199.0f;
                    line[0].z = cM::rndFX(150.0f) + -51111.0f;
                    line[1] = static_cast<const nw4r::math::VEC3 &>(line[0]) + offset;
                    // #B5D7FF
                    if (seen) {
                        linea(streak, line[0], line[1], 6.0f, mColor(0xB5, 0xD7, 0xFF, alpha));
                    }
                }
            }
        }
    }
}

void dWeatherTag_c::moya_c::calc() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    f32 speed = -100.0f;
    u8 maxAlpha = 0xFF;
    if (field_0xB81 && (!env.fn_80024770(8) || env.fn_800247A0(8))) {
        mVec3_c playerPos_ = dAcPy_c::GetLinkM()->mPosition;
        // okay
        mVec3_c unused1(0.0f, -6.0f, 0.0f);
        mVec3_c unused2(0.0f, 220.0f, 0.0f);
        dCamera_c *cam = dScGame_c::getCamera();
        if (cam != nullptr) {
            mVec3_c camPos = cam->getPosition();
            mVec3_c camTgt = cam->getTarget();
            mVec3_c camDir = camTgt - camPos;
            if (camDir.normalizeRS()) {
                mVec3_c dir2 = camDir;
                f32 camSpeed = mPrevCamPos.distance(camPos);
                mPrevCamPos = camPos;
                f32 alpha = camSpeed / 100.0f;
                if (dAcPy_c::GetLinkM()->checkCurrentAction(19 /* FREE_FALL */)) {
                    alpha = camSpeed / 10.0f;
                }
                field_0xB82 = false;
                if (env.getMist().mMode != 0) {
                    maxAlpha = env.getMist().mDecay * 0.7f;
                    if (env.getMist().mDecay >= env.getMist().mAlpha) {
                        env.getMist().mDecay -= env.getMist().mAlpha;
                    } else {
                        env.getMist().mDecay = 0;
                    }
                    speed = -env.getMist().mSpeed;
                    alpha = env.getMist().mDecay / 255.0f;
                    if (env.getMist().mMode != 2) {
                        env.sphere_to_cartesian(0.0f, env.getMist().mDirection, &dir2);
                    }
                    if (env.getMist().mMode == 3) {
                        dir2 = env.getMistPos();
                        env.getMist().mMode = 0;
                    }
                    field_0xB82 = true;
                }
                if (alpha > 1.0f) {
                    alpha = 1.0f;
                }
                sLib::addCalc(&mAlphaScale, alpha * 0.8f + 0.2f, 0.5f, 0.5f, 0.1f);
                mVec3_c rayTgt = camPos + camDir * 1800.0f;
                if (!mInitialSet) {
                    // Set all initial particle positions
                    for (int i = 0; i < NUM; i++) {
                        mParticleBasePos[i] = rayTgt;
                        mParticleOffset[i].x = cM::rndFX(1800.0f);
                        mParticleOffset[i].y = cM::rndFX(1800.0f);
                        mParticleOffset[i].z = cM::rndFX(1800.0f);
                        mMaxAlpha[i] = maxAlpha;
                        mParticleSpeed[i] = cM::rndF(0.4f) + 0.6f;
                    }
                    mInitialSet = true;
                }

                f32 limit = 2000.0f;
                for (int i = 0; i < NUM; i++) {
                    mVec3_c t1;
                    mParticleOffset[i].x += speed * mParticleSpeed[i] * dir2.x;
                    mParticleOffset[i].y += speed * mParticleSpeed[i] * dir2.y;
                    mParticleOffset[i].z += speed * mParticleSpeed[i] * dir2.z;
                    t1 = mParticleBasePos[i] + mParticleOffset[i];
                    f32 dist = t1.distance(rayTgt);
                    if (dist > limit) {
                        if (dist > limit + limit * 0.2f) {
                            // Reset particle position
                            mParticleBasePos[i] = rayTgt;
                            mParticleOffset[i].x = cM::rndFX(1800.0f);
                            mParticleOffset[i].y = cM::rndFX(1800.0f);
                            mParticleOffset[i].z = cM::rndFX(1800.0f);
                        } else {
                            mParticleBasePos[i] = rayTgt;
                            mVec3_c t2;
                            env.get_vectle_calc(&t1, &rayTgt, &t2);
                            t2.normalize();
                            t2.x *= cM::rndF(0.05f) + 1.0f;
                            t2.y *= cM::rndF(0.05f) + 1.0f;
                            t2.z *= cM::rndF(0.05f) + 1.0f;
                            // TODO - operand swap
                            mParticleOffset[i].x = t2.x * limit;
                            mParticleOffset[i].y = t2.y * limit;
                            mParticleOffset[i].z = t2.z * limit;
                        }
                    }

                    t1 = mParticleBasePos[i] + mParticleOffset[i];
                    f32 f5 = t1.distance(rayTgt) / 1800.0f;
                    if (f5 > 1.0f) {
                        f5 = 1.0f;
                    }

                    f32 tmp = (1.0f - f5 * f5);
                    mMaxAlpha[i] = maxAlpha * tmp;
                }
            }
        }
    }
}

void dWeatherTag_c::moya_c::drawXlu() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    if (field_0xB81 && (!env.fn_80024770(8) || env.fn_800247A0(8)) && mInitialSet &&
        (cam == nullptr || !cam->isUnderwater())) {
        mColor tevCol0 = ActorLighting::getLightTev1Color();
        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        mVec3_c v1_ = cam->getPosition(); // unused
        mVec3_c posInCamSpace;
        mVec3_c screenCenter(0.0f, 0.0f, 0.0f);
        mColor tevCol1 = ActorLighting::getLightTev1Color();
        tevCol1.r = tevCol1.r * 0.8f;
        tevCol1.g = tevCol1.g * 0.8f;
        tevCol1.b = tevCol1.b * 0.8f;

        const render::Surface *haze = con(mpTexture, kDosColores, mezcla(NoDepth), tevCol1);
        if (haze == nullptr) {
            return;
        }

        for (int i = 0; i < NUM; i++) {
            f32 distAlphaFactor = 1.0f;
            f32 scale = 300.0f;

            mVec3_c screenPos;
            mVec3_c worldPos(mParticleBasePos[i] + mParticleOffset[i]);
            MTXMultVec(*cameraMtx, worldPos, posInCamSpace);
            mMtx_c mtx2;
            mtx2.transS(posInCamSpace);
            int i1 = -(posInCamSpace.z + 50.0f) / 2.0f;
            scale = -posInCamSpace.z;
            scale = scale / 2000.0f;
            if (scale > 1.0f) {
                scale = 1.0f;
            }
            scale = scale * 3.0f * 300.0f + 300.0f;
            if (i1 > 0) {
                if (i1 < mMaxAlpha[i]) {
                    tevCol0.a = i1;
                } else {
                    tevCol0.a = mMaxAlpha[i];
                }
                if (!field_0xB82) {
                    d3d::worldToScreen(screenPos, worldPos);
                    if (isnan(screenPos.x) || isnan(screenPos.y) || isnan(screenPos.z) ||
                        ((int)screenPos.x == 0 && (int)screenPos.y == 0) || screenPos.z <= 0.0f) {
                        continue;
                    }
                    screenCenter.z = screenPos.z;
                    f32 screenDist = screenCenter.distance(screenPos);
                    if (screenDist < 350.0f) {
                        if (screenDist < 150.0f) {
                            distAlphaFactor = 0.0f;
                        } else {
                            distAlphaFactor = (screenDist - 150.0f) / 200.0f;
                        }
                    }
                }
                tevCol0.a = tevCol0.a * mAlphaScale * distAlphaFactor;
                if (tevCol0.a != 0) {
                    mMtx_c m3;
                    m3.scaleS(scale, scale, 1.0f);
                    MTXConcat(mtx2, m3, mtx2);
                    pon(haze, mtx2, tevCol0);
                }
            }
        }
    }
}

void dWeatherTag_c::near_cloud_c::calc() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    f32 f = 5000.0f;
    dCamera_c *cam = dScGame_c::getCamera();
    if (cam != nullptr && field_0xF5) {
        if (dScGame_c::isCurrentStage("B200") && dAcPy_c::GetLinkM()->mRoomID == 6) {
            mInitialSet = 0;
        } else {
            mVec3_c _linkPos = dAcPy_c::GetLinkM()->getPosition();
            mVec3_c camPos = cam->getPosition();
            mVec3_c camTgt = cam->getTarget();
            mVec3_c camDir = camTgt - camPos;
            if (camDir.normalizeRS()) {
                if (field_0xF6 == 1) {
                    if (env.getField_0x5D6C() != 2) {
                        field_0xF6 = 0;
                    }
                } else {
                    if (dScGame_c::isCurrentStage("B400")) {
                        f = 400.0f;
                    }
                    mVec3_c rayTgt = camPos + camDir * f * 0.5f;
                    if (!mInitialSet) {
                        for (int i = 0; i < NUM; i++) {
                            field_0x18[i].x = rayTgt.x + cM::rndFX(f);
                            field_0x18[i].y = rayTgt.y + cM::rndFX(f);
                            field_0x18[i].z = rayTgt.z + cM::rndFX(f);
                            field_0xE8[i] = 20;
                            field_0x98[i] = cM::rndF(45.0f) + 90.0f;
                            field_0xB8[i] = cM::rndF(360.0f);
                            field_0xD8[i] = cM::rndF(65536.0f);
                            field_0x78[i] = cM::rndF(0.2f) + 0.8f;
                        }
                        mInitialSet = true;
                        field_0xF6 = 0;
                    }

                    mVec3_c cartesian;
                    mVec3_c ex(1.0f, 0.0f, 0.0f);
                    f32 f2, f3;
                    if (dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F020") ||
                        dScGame_c::isCurrentStage("F023") || dScGame_c::isCurrentStage("B400")) {
                        f2 = mAng(dScGame_c::getUpdateFrameCount() * 128).sin() * 2.0f;
                        if (f2 > 1.0f) {
                            f2 = 1.0f;
                        }
                        if (f2 <= 0.0f) {
                            if (env.getField_0x5D6C() == 2) {
                                field_0xF6 = 1;
                            }
                            f2 = 0.0f;
                        }
                        f3 = 280.0f;
                        if (dScGame_c::isCurrentStage("B400")) {
                            if (env.getField_0x38E0() == 0) {
                                f3 = 24.0f;
                            } else {
                                f3 = 35.0f;
                            }
                        }
                    } else {
                        ex = env.wind_influence().getVel();
                        f2 = env.wind_influence().field_0x0C;
                        sLib::chase(&f2, 0.0f, 0.01f);
                        env.setWind(ex, f2);
                        f3 = 400.0f;
                    }

                    
                    for (int i = 0; i < NUM; i++) {
                        env.sphere_to_cartesian(field_0x98[i], field_0xB8[i], &cartesian);
                        f32 s = mAng(field_0xD8[i]).sin();
                        field_0xD8[i] += field_0x78[i] * 45.0f + 10.0f;
                        field_0x98[i] += (field_0x78[i] - 0.5f) * 4.0f * s;
                        field_0xB8[i] += (field_0x78[i] - 0.5f) * 2.0f * s;
                        
                        field_0x18[i].x += cartesian.x * field_0x78[i] * (f3 * 0.15f);
                        field_0x18[i].y += cartesian.y * field_0x78[i] * (f3 * 0.15f);
                        field_0x18[i].z += cartesian.z * field_0x78[i] * (f3 * 0.15f);
                        if (!dScGame_c::isCurrentStage("F000") || !dScGame_c::isCurrentStage("F020") ||
                            !dScGame_c::isCurrentStage("F023") || !dScGame_c::isCurrentStage("B400")) {
                            // @bug (?) This condition is always true since you can't be in all those four stages at the
                            // same time :)
                            field_0x18[i].y += f3 * 0.25 * field_0x78[i];
                        }
                        f32 f4 = f3 * field_0x78[i];
                        field_0x18[i] += ex * f4 * field_0x78[i];
                        if (field_0x18[i].distance(rayTgt) > f) {
                            if (field_0x18[i].distance(rayTgt) > f + f * 0.4f) {
                                field_0x18[i].x = rayTgt.x + cM::rndFX(f);
                                field_0x18[i].y = rayTgt.y + cM::rndFX(f);
                                field_0x18[i].z = rayTgt.z + cM::rndFX(f);
                            } else {
                                mVec3_c result;
                                env.get_vectle_calc(&field_0x18[i], &rayTgt, &result);
                                result.normalize();
                                result.x *= cM::rndF(0.01f) + 0.99f;
                                result.y *= cM::rndF(0.01f) + 0.99f;
                                result.z *= cM::rndF(0.01f) + 0.99f;
                                field_0x18[i].x = rayTgt.x + result.x * f;
                                field_0x18[i].y = rayTgt.y + result.y * f;
                                field_0x18[i].z = rayTgt.z + result.z * f;
                            }
                        }
                        f32 d = rayTgt.distance(field_0x18[i]);
                        field_0xE8[i] = 20;
                        if (dScGame_c::isCurrentStage("B400")) {
                            field_0xE8[i] = 30;
                        } else if (dScGame_c::isCurrentStage("F300") || dScGame_c::isCurrentStage("F301") ||
                                   dScGame_c::isCurrentStage("F301_4")) {
                            field_0xE8[i] = 35;
                        }

                        if (d > f - f * 0.5f) {
                            if (d >= f) {
                                field_0xE8[i] = 0;
                            } else {
                                field_0xE8[i] = ((f - d) / (f * 0.5f)) * (f32)field_0xE8[i];
                            }
                        }

                        field_0xE8[i] = field_0xE8[i] * f2;
                    }
                }
            }
        }
    }
}

void dWeatherTag_c::near_cloud_c::drawXlu() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    dCamera_c *viewCam = dScGame_c::getCamera();
    if (viewCam == nullptr) {
        return;
    }

    f32 fovRatio = viewCam->getScreen()->GetFovy() / 45.0f;
    if (fovRatio >= 1.0f) {
        fovRatio = 1.0f;
    }

    if (field_0xF5 && mInitialSet && (cam == nullptr || !cam->isUnderwater())) {
        // #FFBD7C
        mColor color(0xFF, 0xBD, 0x7C, 0x14);
        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        f32 size = 400.0f;
        mVec3_c camPos = cam->getPosition(); // unused

        if (env.fn_80024770(3) && !env.fn_800247A0(3)) {
            return;
        }
        if (isAirborne()) {
            return;
        }
        if (dScGame_c::isCurrentStage("F023") && noWeatherInThunderheadLocation(true) == true) {
            return;
        }

        if (dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F020") ||
            dScGame_c::isCurrentStage("F023")) {
            color.r = 0xFF;
            color.g = 0xFF;
            color.b = 0xFF;
        } else if (dScGame_c::isCurrentStage("B400")) {
            if (env.getField_0x38E0() == 0) {
                color.r = 0xB9;
                color.g = 0xBE;
                color.b = 0xC3;
            } else {
                color.r = 0xA5;
                color.g = 0xAA;
                color.b = 0xAF;
            }
            size = 300.0f;
        }

        // Nubecillas translúcidas que pasan flotando junto a la cámara.
        const render::Surface *cloud = con(mpTexture, kDosColores, mezcla(NoDepth), color);
        if (cloud == nullptr) {
            return;
        }

        // PORT: bucle por vertice
        for (int i = 0; i < NUM; i++) {
            mVec3_c viewPos;
            mVec3_c worldPos(field_0x18[i]);
            MTXMultVec(*cameraMtx, worldPos, viewPos);
            mMtx_c mtx;
            mtx.transS(viewPos);
            int alpha = -(viewPos.z + 100.0f) / 2.0f;
            f32 dist = -viewPos.z / 400.0f;
            // @bug The result is discarded
            cM::minMaxLimit(dist, 0.0f, 1.0f);
            dist = dist * fovRatio;
            if (alpha > 0) {
                if (alpha < field_0xE8[i]) {
                    color.a = alpha;
                } else {
                    color.a = field_0xE8[i];
                }
                if (color.a != 0) {
                    f32 s = size * dist;
                    mtx.scaleM(s, s, 1.0f);
                    mtx.ZrotM(mAng(dScGame_c::getUpdateFrameCount() * 500));
                    pon(cloud, mtx, color);
                }
            }
        }
    }
}

void dWeatherTag_c::lightning_c::calc() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    if (cam == nullptr) {
        return;
    }

    mVec3_c camPos = cam->getPosition();
    mVec3_c camTgt = cam->getTarget();
    mVec3_c camDir = camTgt - camPos;
    camDir.y = 0.0f;
    if (!camDir.normalizeRS()) {
        return;
    }

    f32 intensity = 0.35f;
    if (!dScGame_c::isCurrentStage("B301") && !dScGame_c::isCurrentStage("F023")) {
        return;
    }
    if (dScGame_c::isCurrentStage("B301") && field_0x4CC == 0 && isInTentalusBossRoomAfterDefeat()) {
        return;
    }

    if (dScGame_c::isCurrentStage("F023")) {
        intensity = 1.0f;
        if (!(field_0x4CC != 0 || env.getSpfSetting().mIdxStart == 3 || env.getSpfSetting().mIdxStart == 1 ||
              (env.getSpfSetting().mIdxStart == 10 && env.getSpfSetting().mIdxEnd == 1))) {
            return;
        }
        if ((int)camPos.x == -111947 || env.getSpfSetting().mIdxStart == 3 || env.getSpfSetting().mIdxStart == 1) {
            field_0x4D4 = 1;
        }
        if (DungeonflagManager::sInstance->getCounterOrFlag(3, 8)) {
            field_0x4D4 = 0;
        }
        if (field_0x4D4 == 0) {
            return;
        }
    }

    switch (field_0x4CC) {
        case 0:
            if (cM::rndInt(150) == 0) {
                field_0x4D0 = 30;
                field_0x4CC++;
            }
            break;
        case 1:
            sLib::addCalc(
                env.getField_0x5D48Ptr(), intensity * 0.7f + intensity * cM::rndF(0.3f), 0.5f, 0.1f, 0.001f
            );
            field_0x4D0--;
            if (field_0x4D0 <= 0) {
                field_0x4CC++;
            }
            if (field_0x4C8 == 0 && cM::rndInt(15) == 0) {
                field_0x4C8 = 10;
            }
            break;
        case 2:
            sLib::chase(env.getField_0x5D48Ptr(), 0.0f, 0.01f);
            if (env.getField_0x5D48() <= 0.0001f) {
                env.setField_0x5D48(0.0f);
                field_0x4CC = 0;
            }
            if (field_0x4C8 == 0 && cM::rndInt(15) == 0) {
                field_0x4C8 = 10;
            }
            break;
    }

    if (field_0x4C8 >= 10) {
        mVec3_c pos = camPos + camDir * 40000.0f;
        const f32 z = cM::rndFX(40000.0f); // CodeWarrior calcula los argumentos de derecha a izquierda
        mVec3_c start(cM::rndFX(40000.0f), 2000.0f, z);
        field_0x18[0] = pos + start;
        field_0x18[0].y -= 500.0f;
        f32 dist = (field_0x18[0] - camPos).absXZ() / 10.0f;
        if (dist < 20.0f) {
            dist = 20.0f;
        } else if (dist > 200.0f) {
            // @bug (?) 200.0f was probably intended here
            dist = 300.0f;
        }
        for (int i = 1; i < 100; i++) {
            const f32 z = cM::rndFX(dist / 1.6f);
            mVec3_c step(cM::rndFX(dist / 1.6f), dist, z);
            field_0x18[i] = field_0x18[i - 1] + step;
        }
        field_0x4C8--;
    } else if (field_0x4C8 != 0) {
        field_0x4C8--;
    }
}

void dWeatherTag_c::lightning_c::drawXlu() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    mVec3_c camPos = cam->getPosition(); // unused
    if (!dScGame_c::isCurrentStage("B301") && !dScGame_c::isCurrentStage("F023")) {
        return;
    }
    if (dScGame_c::isCurrentStage("B301") && field_0x4CC == 0 && isInTentalusBossRoomAfterDefeat()) {
        return;
    }
    if (dScGame_c::isCurrentStage("F023")) {
        if (!(field_0x4CC != 0 || env.getSpfSetting().mIdxStart == 3 || env.getSpfSetting().mIdxStart == 1 ||
              (env.getSpfSetting().mIdxStart == 10 && env.getSpfSetting().mIdxEnd == 1))) {
            return;
        }
        if (field_0x4D4 == 0) {
            return;
        }
    }

    if (field_0x4C8 > 0) {
        // El rayo a lo lejos: cien puntos unidos. #A0FFFF
        const mColor color(0xA0, 0xFF, 0xFF, (u8)((field_0x4C8 + cM::rndInt(field_0x4C8)) * 2));
        const u8 width = (field_0x4C8 + cM::rndInt(field_0x4C8)) * 2;
        if (escena()) {
            const render::Surface *bolt = superficie(kColor, mezcla(DepthWritten));
            for (int i = 1; i < 100; i++) {
                linea(bolt, field_0x18[i - 1], field_0x18[i], width, color);
            }
        }
    }
}

void dWeatherTag_c::sunflare_stars_c::remove() {
    m3d::scnLeaf_c::remove();
}

void dWeatherTag_c::sunflare_stars_c::calc() {
    // NONMATCHING - saved registers of the light and the manager are swapped
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    mVec3_c camPos = cam->getPosition();
    mVec3_c camDir = cam->getTarget() - cam->getPosition();
    if (GetInstance() == nullptr) {
        return;
    }
    GetInstance()->setField_0x4288(mVec3_c(999999.9f, 999999.9f, 999999.9f));
    if (!field_0x1C0) {
        return;
    }

    EGG::LightObject *light = m3d::getLightMgr(0)->GetLightObject(3);
    if (light == nullptr) {
        return;
    }
    if (dScGame_c::currentSpawnInfo.isNight()) {
        return;
    }
    if (dScGame_c::isCurrentStage("B301") && !DungeonflagManager::sInstance->getCounterOrFlag(3, 8)) {
        return;
    }
    if (dScGame_c::isCurrentStage("B400") && env.getSpfSetting().mIdxStart == 1) {
        return;
    }

    field_0x058 = mVec3_c(-light->GetDir().x, -light->GetDir().y, -light->GetDir().z);
    if (!field_0x058.normalizeRS()) {
        return;
    }
    mVec3_c sunOffset = field_0x058;
    sunOffset *= 4665.0f;
    if (!camDir.normalizeRS()) {
        return;
    }
    mVec3_c viewOffset = camDir;
    viewOffset *= 3422.0f;
    field_0x028 = camPos + viewOffset;
    field_0x040 = camPos + sunOffset;
    if (field_0x040.y < camPos.y) {
        return;
    }

    d3d::worldToScreen(field_0x04C, field_0x040);
    if (isnan(field_0x04C.x) || isnan(field_0x04C.y) || isnan(field_0x04C.z)) {
        field_0x04C.set(999999.0f, 999999.0f, 999999.0f);
    }
    d3d::worldToScreen(field_0x034, field_0x028);
    if (isnan(field_0x034.x) || isnan(field_0x034.y) || isnan(field_0x034.z)) {
        field_0x034.set(-999999.0f, -999999.0f, -999999.0f);
    }
    GetInstance()->setField_0x4288(field_0x04C);

    f32 dz, dy, dx;
    dx = field_0x034.x - field_0x04C.x;
    dy = field_0x034.y - field_0x04C.y;
    dz = field_0x034.z - field_0x04C.z;
    f32 dist = EGG::Math<f32>::sqrt(dx * dx + dy * dy + dz * dz);
    int numVisible = 0;
    if (!cam->isUnderwater()) {
        for (int i = 0; i < 16; i++) {
            if (field_0x068[i].field_0x08 >= 0xFFFFFD && (field_0x04C.z > 1.0f) == false) {
                numVisible++;
            }
        }
    }

    field_0x1B8 = numVisible / 16.0f;
    sLib::chase(&field_0x1B4, field_0x1B8, std::fabsf(field_0x1B4 - numVisible / 16.0f) * 0.5f);
    dLightEnv_c::GetPInstance()->set0x35B0_i(field_0x1B4);
    sLib::chase(
        &field_0x1AC, field_0x1B4 * (1.0f - dist * 0.8f / dGfx_c::getCurrentScreenHeightF()) * 0.6f + 0.4f, 0.05f
    );
    sLib::chase(&field_0x1B0, field_0x1B4 * 255.0f, 32.0f);

    mVec3_c probe(36.0f, 0.0f, 0.0f);
    for (int i = 0; i < 16; i++) {
        int x = field_0x04C.x + (int)probe.x;
        int y = field_0x04C.y + (int)probe.y;
        if (x > -dGfx_c::getWidth4x3Limit() && x < dGfx_c::getWidth4x3Limit() &&
            y > -dGfx_c::getCurrentScreenHeightLimit() && y < dGfx_c::getCurrentScreenHeightLimit()) {
            d3d::insertNode(&field_0x068[i], x, y);
        } else {
            field_0x068[i].field_0x08 = 0;
        }
        probe.rotZ(0x1000);
    }
}

void dWeatherTag_c::sunflare_stars_c::drawOpa() {
    // NONMATCHING - reparto de registros FPR en el bucle de estrellas (la constante 300.0f)

    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    if (cam == nullptr) {
        return;
    }
    if (GetInstance() == nullptr) {
        return;
    }
    if (!field_0x1C0) {
        return;
    }
    if (dScGame_c::isCurrentStage("B301") && !DungeonflagManager::sInstance->getCounterOrFlag(3, 8)) {
        return;
    }
    if (dScGame_c::isCurrentStage("B400") && env.getSpfSetting().mIdxStart == 1) {
        return;
    }

    if (!dScGame_c::currentSpawnInfo.isNight()) {
        if (field_0x040.y < cam->getPosition().y) {
            return;
        }

        // El disco del sol, de dos colores.
        mColor color;
        // #DC783C
        color.r = 0xDC;
        color.g = 0x78;
        color.b = 0x3C;
        color.a = 0xFF;
        const render::Surface *disc = con(field_0x018, kDosColores, mezcla(NoDepth), color);
        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        mVec3_c viewPos;
        MTXMultVec(*cameraMtx, field_0x040, viewPos);
        mMtx_c mtx;
        mtx.transS(viewPos);
        mtx.scaleM(2500.0f, 2500.0f, 0.0f);
        // #FFDDC8
        color.r = 0xFF;
        color.g = 0xDD;
        color.b = 0xC8;
        color.a = 0xFF;
        pon(disc, mtx, color);
        return;
    }

    // The stars of a constellation
    static mVec3_c sFixedStars[16] = {
        mVec3_c(9000.0f, 20000.0f, -3000.0f),    mVec3_c(10400.0f, 20000.0f, 0.0f),
        mVec3_c(9700.0f, 16000.0f, 1200.0f),     mVec3_c(10300.0f, 14600.0f, 2300.0f),
        mVec3_c(11100.0f, 12600.0f, 1900.0f),    mVec3_c(11000.0f, 10900.0f, 4000.0f),
        mVec3_c(10100.0f, 12200.0f, 5200.0f),    mVec3_c(3900.0f, 11100.0f, 6300.0f),
        mVec3_c(-7421.0f, 31005.0f, 18798.0f),   mVec3_c(-10937.0f, 28000.0f, 15000.0f),
        mVec3_c(-10000.0f, 24902.0f, 18400.0f),  mVec3_c(-9400.0f, 22500.0f, 15900.0f),
        mVec3_c(-9179.0f, 21300.0f, 14300.0f),   mVec3_c(-10300.0f, 22000.0f, 21000.0f),
        mVec3_c(-16000.0f, 25500.0f, 20000.0f),  mVec3_c(0.0f, 30000.0f, 19000.0f),
    };
    static mColor sStarColors[4] = {
        mColor(0xFF, 0xBE, 0xC8, 0xA0),
        mColor(0xC8, 0xFF, 0xBE, 0x78),
        mColor(0xC8, 0xBE, 0xFF, 0x50),
        mColor(0xFF, 0xFF, 0xFF, 0xC8),
    };

    // #DCE6FF
    mColor color(0xDC, 0xE6, 0xFF, 0xFF);
    // Cielo estrellado que titila.
    const render::Surface *star = con(field_0x01C, kImagen, suma(NoDepth));
    mVec3_c camPos = cam->getPosition();
    f32 unused = -1.0f; // sin uso, tambien en el original (la constante esta en .sdata2)
    f32 fovRatio = cam->getScreen()->GetFovy() / 45.0f;
    if (fovRatio >= 1.0f) {
        fovRatio = 1.0f;
    }
    f32 zoom = 1.0f - fovRatio;
    f32 baseScale = (1.0f - zoom) * 2.0f;
    static f32 sStarRot;
    { extern unsigned swCieloEdad; static unsigned edad; if (edad != swCieloEdad) edad = swCieloEdad, sStarRot = 0.0f; } // en las pruebas, cada escena empieza como al encender: estrellas, luna y nubes
    sStarRot += 100.0f;
    f32 height = 0.0f;
    f32 size;
    int angle = 0;
    int angleStep = 0;
    // PORT: bucle por vertice
    for (int i = 0; i < 700; i++) {
        mMtx_c mtx;
        mVec3_c offset;
        if (i < 16) {
            offset.x = sFixedStars[i].x;
            offset.y = sFixedStars[i].y;
            offset.z = sFixedStars[i].z;
            if (i <= 7) {
                // #C3E6FF
                color.r = 0xC3;
                color.g = 0xE6;
                color.b = 0xFF;
                color.a = 0xE6;
                size = 220.0f;
            } else if (i == 8 || i == 15) {
                // #FF829B
                color.r = 0xFF;
                color.g = 0x82;
                color.b = 0x9B;
                color.a = 0xFF;
                size = 540.0f;
            } else if (i == 14) {
                // #9BE6FF
                color.r = 0x9B;
                color.g = 0xE6;
                color.b = 0xFF;
                color.a = 0xFF;
                size = 480.0f;
            } else {
                // #CDE6FF
                color.r = 0xCD;
                color.g = 0xE6;
                color.b = 0xFF;
                color.a = 0xC8;
                size = 360.0f;
            }
            size -= zoom * (size * 0.5f);
        } else {
            size = (i & 0x1F) * 0.03125f + 0.8f;
            f32 ratio = 1.0f - height * (1.0f / 202.0f);
            f32 dist = 300.0f;
            offset.x = ratio * (dist * -mAng(angle - 0x8000).sin());
            offset.y = height;
            offset.z = ratio * (dist * mAng(angle - 0x8000).cos());
            angle += angleStep;
            angleStep += 0x8CA;
            f32 heightRatio = height / 200.0f;
            height += heightRatio * heightRatio * heightRatio * 3.0f + 1.0f;
            if (height > 200.0f) {
                height = i / 700.0f * 20.0f;
            }
            color.r = sStarColors[i & 3].r;
            color.g = sStarColors[i & 3].g;
            color.b = sStarColors[i & 3].b;
            color.a = (i & 0x3F) + 70.0f;
        }

        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        mVec3_c viewPos;
        mVec3_c worldPos;
        const mVec3_c &moon = GetInstance()->getField_0x4294();
        mVec3_c moonPos(moon.x, moon.y, moon.z);
        worldPos.x = camPos.x + offset.x;
        worldPos.y = camPos.y + offset.y;
        worldPos.z = camPos.z + offset.z;
        if (dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F020")) {
            // Don't draw stars in front of the moon
            mVec3_c screenPos;
            d3d::worldToScreen(screenPos, worldPos);
            if (isnan(screenPos.x) || isnan(screenPos.y) || isnan(screenPos.z)) {
                screenPos.set(-999999.0f, -999999.0f, -999999.0f);
            }
            if (screenPos.z <= 0.0f) {
                continue;
            }
            screenPos.z = moonPos.z;
            if (moonPos.distance(screenPos) < 180.0f) {
                continue;
            }
        }

        MTXMultVec(*cameraMtx, worldPos, viewPos);
        f32 twinkle = std::fabsf(mAng((i * 500 + dScGame_c::getUpdateFrameCount()) * 512).sin());
        mtx.transS(viewPos);
        mtx.ZrotM(mAng(sStarRot));
        f32 scale = twinkle * (baseScale * size);
        mtx.scaleM(scale, scale, 0.0f);
        color.a = color.a * 0.8f;
        if (color.a != 0) {
            pon(star, mtx, color);
        }
    }
}

void dWeatherTag_c::sunflare_stars_c::drawXlu() {
    // NONMATCHING - quedan punteros temporales sin propagar (camDir, destellos) y registros

    static const f32 sFlareSizes[7] = {6000.0f, 4000.0f, 725.0f, 500.0f, 200.0f, 150.0f, 125.0f};
    static const f32 sFlareDistances[7] = {0.0f, 0.0f, 3.0f, 2.5f, 2.0f, 3.1f, 3.4f};

    dLightEnv_c &env = dLightEnv_c::GetInstance();
    if (m3d::getCurrentCameraID() != 0) {
        return;
    }
    if (!field_0x1C0) {
        return;
    }
    if (env.fn_80024770(1) && !env.fn_800247A0(1)) {
        return;
    }
    if (dScGame_c::isCurrentStage("B400") && env.getSpfSetting().mIdxStart == 1) {
        return;
    }
    if (dScGame_c::currentSpawnInfo.getTimeOfDay() == SpawnInfo::NIGHT) {
        return;
    }
    if (dScGame_c::isCurrentStage("B301") && !DungeonflagManager::sInstance->getCounterOrFlag(3, 8)) {
        return;
    }

    field_0x1A8 = (field_0x1A8 * 3.0f + 0.01f + 1.0f) / 4.0f;
    dCamera_c *cam = dScGame_c::getCamera();
    mVec3_c camPos = cam->getPosition();
    mVec3_c camDir = cam->getTarget() - cam->getPosition();
    if (!camDir.normalizeRS()) {
        return;
    }
    if (field_0x058.dot(camDir) <= 0.0f) {
        return;
    }
    if (field_0x040.y < camPos.y) {
        return;
    }
    if (field_0x1B4 < 0.001f) {
        return;
    }

    static mColor sFlareColors[7] = {
        mColor(0xFF, 0xDE, 0xC8, 0x80), mColor(0xC8, 0xC8, 0x9B, 0x0F), mColor(0xEB, 0xDC, 0xB4, 0x64),
        mColor(0xE1, 0xFF, 0xB4, 0x50), mColor(0xCD, 0xEB, 0x8C, 0x3C), mColor(0xCD, 0xB4, 0xB4, 0x3C),
        mColor(0xE1, 0xFF, 0xA0, 0x50),
    };

    if (field_0x1B8 > 0.628f) {
        f32 intensity = (field_0x1B4 - 0.5f) * 2.0f;
        f32 wave1 = field_0x1BC.sin();
        f32 wave2 = mAng(field_0x1BC + 0x4000).sin();
        if (dScGame_c::isCurrentStage("F000") && dScGame_c::currentSpawnInfo.layer == 28) {
            field_0x1BC += mAng(cM::rndInt(1000) + 285);
        } else {
            field_0x1BC += mAng(cM::rndInt(400) + 100);
        }

        // Rayos alargados que giran alrededor del sol.
        f32 length = 8000.0f;
        f32 width = 200.0f;
        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        GXColor color;
        color.a = 0x20;
        mVec3_c viewPos;
        transformVec(cameraMtx, field_0x040, viewPos);
        // #FFDDC8
        color.r = 0xFF;
        color.g = 0xDD;
        color.b = 0xC8;
        f32 length2 = length * (intensity * (-wave1 * 0.6f + 0.7f));
        f32 length1 = length * (intensity * (wave1 * 0.6f + 0.7f));
        f32 length3 = length2 * (intensity * (wave2 * 0.5f + 0.6f));
        f32 length4 = length2 * (intensity * (-wave2 * 0.5f + 0.6f));
        if (color.a > field_0x1B0 / 8.0f) {
            color.a = field_0x1B0 / 8.0f;
        }
        const render::Surface *ray = con(field_0x018, kDosColores, mezcla(NoDepth), color);

        mMtx_c mtx;
        mtx.transS(viewPos);
        mtx.ZrotM(mAng(field_0x1AC * 2731.0f));
        mtx.scaleM(width, field_0x1AC * length2 * 0.65, 1.0f);
        pon(ray, mtx, color);

        mtx.transS(viewPos);
        mtx.ZrotM(mAng(8192.0f - field_0x1AC * 5461.0f));
        mtx.scaleM(width, field_0x1AC * length1 * 0.9f, 1.0f);
        pon(ray, mtx, color);

        mtx.transS(viewPos);
        mtx.ZrotM(mAng(field_0x1AC * 3641.0f + 16384.0f));
        mtx.scaleM(width, field_0x1AC * length3, 1.0f);
        pon(ray, mtx, color);

        mtx.transS(viewPos);
        mtx.ZrotM(mAng(24576.0f - field_0x1AC * 2731.0f));
        mtx.scaleM(width, field_0x1AC * length4 * 0.85f, 1.0f);
        pon(ray, mtx, color);

        color.a = 0x10;
        if (color.a > field_0x1B0 / 16.0f) {
            color.a = field_0x1B0 / 16.0f;
        }

        mtx.transS(viewPos);
        mtx.ZrotM(mAng(field_0x1AC * 5461.0f + 3641.0f));
        mtx.scaleM(width, field_0x1AC * length2 * 0.7f, 1.0f);
        pon(ray, mtx, color);

        mtx.transS(viewPos);
        mtx.ZrotM(mAng(28217.0f - field_0x1AC * 3641.0f));
        mtx.scaleM(width, field_0x1AC * length1 * 0.75f, 1.0f);
        pon(ray, mtx, color);
    }

    d3d::worldToScreen(field_0x034, field_0x028);
    if (isnan(field_0x034.x) || isnan(field_0x034.y) || isnan(field_0x034.z)) {
        // @bug field_0x034 was probably intended here
        field_0x04C.set(-999999.0f, -999999.0f, -999999.0f);
    }

    mColor color = sFlareColors[0];
    f32 dz, dy, dx;
    dx = field_0x034.x - field_0x04C.x;
    dy = field_0x034.y - field_0x04C.y;
    dz = field_0x034.z - field_0x04C.z;
    f32 dist = EGG::Math<f32>::sqrt(dx * dx + dy * dy + dz * dz);
    f32 alpha = field_0x1B4 * (color.a * (1.0f - dist / dGfx_c::getCurrentScreenHeightF()));
    if (alpha < 0.0f) {
        return;
    }
    if (alpha > color.a) {
        alpha = color.a;
    }
    color.a = alpha;

    {
        // Resplandor grande y cálido centrado en el sol.
        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        mVec3_c viewPos;
        transformVec(cameraMtx, field_0x040, viewPos);
        // #C84664
        color.r = 0xC8;
        color.g = 0x46;
        color.b = 0x64;
        const render::Surface *glow = con(field_0x024, kDosColores, suma(NoDepth), color);
        mMtx_c mtx;
        mtx.transS(viewPos);
        mtx.scaleM(sFlareSizes[0], sFlareSizes[0], sFlareSizes[0]);
        // #E18C28
        color.r = 0xE1;
        color.g = 0x8C;
        color.b = 0x28;
        pon(glow, mtx, color);
    }

    {
        // Anillo alrededor del sol: un cuarto en la imagen, que se repite en espejo.
        mColor ringColor = sFlareColors[1];
        if (ringColor.a > field_0x1B0) {
            ringColor.a = field_0x1B0;
        }
        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        mVec3_c viewPos;
        transformVec(cameraMtx, field_0x040, viewPos);
        mMtx_c mtx;
        mtx.transS(viewPos);
        mtx.scaleM(sFlareSizes[1], sFlareSizes[1], sFlareSizes[1]);
        pon(con(field_0x020, kImagen, suma(DepthTested)), mtx, ringColor, 2.0f);
    }

    // Destellos de lente, en línea entre el sol y el centro de la vista.
    const render::Surface *flare = con(field_0x024, kImagen, suma(NoDepth));
    f32 lineLength = field_0x040.distance(field_0x028);
    mVec3_c lineDir = field_0x028 - field_0x040;
    if (!lineDir.normalizeRS()) {
        return;
    }
    for (int i = 2; i < 7; i++) {
        mVec3_c worldPos = field_0x040;
        worldPos += lineDir * (field_0x1A8 * (lineLength * sFlareDistances[i]) * 0.5f);
        mVec3_c screenPos;
        d3d::worldToScreen(screenPos, worldPos);

        mColor flareColor = sFlareColors[i];
        f32 dz, dy, dx;
        dx = screenPos.x - field_0x04C.x;
        dy = screenPos.y - field_0x04C.y;
        dz = screenPos.z - field_0x04C.z;
        f32 flareDist = EGG::Math<f32>::sqrt(dx * dx + dy * dy + dz * dz);
        f32 flareAlpha = flareColor.a * (flareDist / dGfx_c::getCurrentScreenHeightF());
        if (flareAlpha > flareColor.a) {
            flareAlpha = flareColor.a;
        } else if (flareAlpha < 0.0f) {
            flareAlpha = 0.0f;
        }
        flareColor.a = flareAlpha;
        if (flareColor.a > field_0x1B0) {
            flareColor.a = field_0x1B0;
        }

        f32 flicker = mAng(i * 3000 + dScGame_c::getUpdateFrameCount() * 1024).sin() + 0.96f;
        if (flicker > 1.0f) {
            flicker = 1.0f;
        } else if (flicker > 0.0f) {
            flareColor.a = flareColor.a * (flicker * 0.5f + 0.5f);
        } else {
            flareColor.a = flareColor.a * 0.5f;
        }

        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        mVec3_c viewPos;
        transformVec(cameraMtx, worldPos, viewPos);
        mMtx_c mtx;
        mtx.transS(viewPos);
        f32 scale = field_0x1B4 * sFlareSizes[i];
        mtx.scaleM(scale, scale, 1.0f);
        pon(flare, mtx, flareColor);
    }
}

void dWeatherTag_c::moon_c::doCreate() {
    field_0x18 = (EGG::ResTIMG *)dAcObjBase_c::getOarcFile("Common", "tex/moon.bti");
    field_0x1C = (EGG::ResTIMG *)dAcObjBase_c::getOarcFile("Common", "tex/vr_lenzf_tex.bti");
    field_0x20 = (EGG::ResTIMG *)dAcObjBase_c::getOarcFile("Common", "tex/moon_alpha.bti");
}

void dWeatherTag_c::moon_c::remove() {
    m3d::scnLeaf_c::remove();
}

void dWeatherTag_c::moon_c::calc() {
    // TODO
}

void dWeatherTag_c::moon_c::drawOpa() {
    mColor color;
    dCamera_c *cam = dScGame_c::getCamera();
    if (cam == nullptr) {
        return;
    }
    if (GetInstance() == nullptr) {
        return;
    }
    if (!(dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F020")) ||
        !dScGame_c::currentSpawnInfo.isNight()) {
        return;
    }
    EGG::LightObject *light = m3d::getLightMgr(0)->GetLightObject(3);
    if (light == nullptr) {
        return;
    }

    mVec3_c moonDir = -light->GetDir();
    if (!moonDir.normalizeRS()) {
        return;
    }
    mVec3_c offset = moonDir;
    offset *= 4000.0f;
    mVec3_c camPos = cam->getPosition();
    mVec3_c camDir;
    camDir = cam->getTarget() - cam->getPosition();
    mVec3_c worldPos;
    worldPos = camPos + offset;
    mVec3_c screenPos;
    d3d::worldToScreen(screenPos, worldPos);
    if (isnan(screenPos.x) || isnan(screenPos.y) || isnan(screenPos.z)) {
        screenPos.set(-999999.0f, -999999.0f, -999999.0f);
    }
    GetInstance()->setField_0x4294(screenPos);
    if (screenPos.z <= 0.0f) {
        return;
    }
    if (moonDir.dot(camDir) <= 0.0f) {
        return;
    }

    // Halo azulado alrededor de la luna.
    EGG::Matrix34f haloCameraMtx(
        EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
        EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
        EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
        EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
    );
    mVec3_c haloPos;
    MTXMultVec(*haloCameraMtx, worldPos, haloPos);
    mMtx_c haloMtx;
    haloMtx.transS(haloPos);
    haloMtx.scaleM(3500.0f, 3500.0f, 3500.0f);
    // #00C8B9
    color.r = 0x00;
    color.g = 0xC8;
    color.b = 0xB9;
    color.a = 0xFF;
    pon(con(field_0x1C, kImagen, suma(NoDepth)), haloMtx, color);

    static s16 sRot;
    static f32 sPrevAngle;
    { extern unsigned swCieloEdad; static unsigned edad; if (edad != swCieloEdad) edad = swCieloEdad, sRot = 0, sPrevAngle = 0.0f; }
    cam = dScGame_c::getCamera();
    mVec3_c pos = cam->getPosition();
    mVec3_c tgt = cam->getTarget();
    mVec3_c dir = pos - tgt;
    s16 rot = 0;
    f32 angle = cM::atan2f(dir.x, dir.z);
    f32 diff = sPrevAngle - angle;
    if (diff < -3.1415927f) {
        diff += 6.2831855f;
    } else if (diff > 3.1415927f) {
        diff -= 6.2831855f;
    }
    if (diff > 0.001f || diff < -0.001f) {
        rot = diff * -7000.0f;
    }
    sPrevAngle = angle;
    sRot += rot;

    // La fase gira en la pantalla cuando gira la cámara.
    const native::Image *face = imagen(field_0x18), *phase = imagen(field_0x20);
    if (face == nullptr || phase == nullptr || !escena()) {
        return;
    }
    render::Surface moon = mano::surface(kFase, mezcla(NoDepth));
    moon.image[0] = face;
    moon.image[1] = phase;
    EGG::Matrix34f cameraMtx(
        EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
        EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
        EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
        EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
    );
    mVec3_c viewPos;
    MTXMultVec(*cameraMtx, worldPos, viewPos);
    mMtx_c mtx;
    mtx.transS(viewPos);
    mtx.ZrotM(mAng(sRot));
    mtx.scaleM(2000.0f, 2000.0f, 2000.0f);
    // #FFEBBE
    color.r = 0xFF;
    color.g = 0xEB;
    color.b = 0xBE;
    color.a = 0xFF;
    pon(render::keepSurface(moon), mtx, color);
}

void dWeatherTag_c::clouds_c::doCreate() {
    field_0x18 = (EGG::ResTIMG *)dAcObjBase_c::getOarcFile("Common", "tex/Cloud00.bti");
    field_0x1C = (EGG::ResTIMG *)dAcObjBase_c::getOarcFile("Common", "tex/Cloud01.bti");
    field_0x20 = (EGG::ResTIMG *)dAcObjBase_c::getOarcFile("Common", "tex/Cloud02.bti");
}

void dWeatherTag_c::clouds_c::remove() {
    m3d::scnLeaf_c::remove();
}

void dWeatherTag_c::clouds_c::init() {
    for (int i = 0; i < NUM; i++) {
        mBasePos[i].setZero();
        mOffset[i].set(0.0f, 0.0f, 0.0f);
        mScale[i] = 4000.0f;
        mAlpha[i] = 0xFF;
        mRot[i] = 0;
        mSpeed[i] = 0.0f;
        mAngle[i] = 0.0f;
    }
    field_0x2DD8 = 0;
    field_0x2DD9 = 0;
}

void dWeatherTag_c::clouds_c::calc() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    mVec3_c camPos = cam->getPosition();
    mVec3_c camTgt = cam->getTarget();
    mVec3_c camDir = camTgt - camPos;
    u8 alpha = ActorLighting::getLightTev1Color().a;
    f32 range = 40000.0f;
    if (cam == nullptr) {
        return;
    }
    if (GetInstance() == nullptr) {
        return;
    }
    if (!field_0x2DD9) {
        return;
    }
    if (!camDir.normalizeRS()) {
        return;
    }

    mVec3_c center = camPos;
    f32 scaleBase = 4000.0f;
    f32 scaleRange = 7000.0f;
    f32 speedBase = 10.0f;
    f32 speedRange = 35.0f;
    f32 height = -5500.0f;
    f32 fovRatio = cam->getScreen()->GetFovy() / 45.0f;
    if (fovRatio >= 1.0f) {
        fovRatio = 1.0f;
    }

    if (dScGame_c::isCurrentStage("B301")) {
        scaleBase = 6000.0f;
        scaleRange = 12000.0f;
        speedBase = 50.0f;
        speedRange = 20.0f;
        range = 30000.0f;
    } else if (dScGame_c::isCurrentStage("F300") || dScGame_c::isCurrentStage("S300") ||
               dScGame_c::isCurrentStage("F300_1") || dScGame_c::isCurrentStage("F301") ||
               dScGame_c::isCurrentStage("F301_1") || dScGame_c::isCurrentStage("F301_2") ||
               dScGame_c::isCurrentStage("F301_3") || dScGame_c::isCurrentStage("F301_4") ||
               dScGame_c::isCurrentStage("F302") || dScGame_c::isCurrentStage("F301_6")) {
        scaleBase = 4000.0f;
        scaleRange = 7000.0f;
        speedBase = 30.0f;
        speedRange = 40.0f;
        range = 20000.0f;
    } else if (dScGame_c::isCurrentStage("F000")) {
        scaleBase = 6000.0f;
        scaleRange = 9000.0f;
    } else if (dScGame_c::isCurrentStage("F023")) {
        center.set(-135061.0f, 25000.0f, -84834.0f);
        scaleBase = 9000.0f;
        scaleRange = 20000.0f;
        range = 60000.0f;
    } else if (dScGame_c::isCurrentStage("F020")) {
        f32 ratio = camPos.y / 22000.0f;
        if (ratio < 0.0f) {
            ratio = 0.0f;
        }
        if (ratio > 1.0f) {
            ratio = 1.0f;
        }
        if (ratio < 0.5f) {
            ratio = 0.0f;
        } else {
            ratio = (ratio - 0.5f) * 2.0f;
        }
        scaleBase = 5000.0f;
        scaleRange = 9000.0f;
        range = 25000.0f - ratio * 10000.0f;
    } else if (dScGame_c::isCurrentStage("B400")) {
        speedBase = speedBase * 2.0f;
        scaleBase = 5000.0f;
        scaleRange = 9500.0f;
        range = 30000.0f;
        alpha = 0xB9;
        if (env.getField_0x38E0() != 0) {
            speedBase = 30.0f;
            speedRange = 25.0f;
            alpha = 0x91;
        }
    }

    if (!field_0x2DD8) {
        for (int i = 0; i < NUM; i++) {
            mBasePos[i] = center;
            mOffset[i].x = cM::rndFX(range);
            mOffset[i].y = cM::rndFX(range);
            if (dScGame_c::isCurrentStage("F020")) {
                mOffset[i].y = cM::rndF(47000.0f) + -17000.0f;
                if (mOffset[i].y < 6500.0f && mOffset[i].y > 0.0f) {
                    mOffset[i].y += 65000.0f;
                } else if (mOffset[i].y > -4000.0f && mOffset[i].y < 0.0f) {
                    mOffset[i].y -= 4000.0f;
                }
            }
            mOffset[i].z = cM::rndFX(range);
            mAlpha[i] = alpha;
            if (dScGame_c::isCurrentStage("F023")) {
                f32 ratio = i / 300.0f;
                mOffset[i].y = i * -130.0f;
                f32 scale = ratio * 0.6f + 0.4f;
                mOffset[i].x = scale * cM::rndFX(range);
                mOffset[i].z = scale * cM::rndFX(range);
            }
            mRot[i] = cM::rndF(65536.0f);
            mSpeed[i] = cM::rndF(speedRange) + speedBase;
            mAngle[i] = cM::rndF(360.0f);
        }
        field_0x2DD8 = 1;
    }

    mAng(dScGame_c::getUpdateFrameCount() * 128).sin(); // unused
    mVec3_c wind(1.0f, 0.0f, 0.0f);
    if (dScGame_c::isCurrentStage("F300") || dScGame_c::isCurrentStage("F300_1") ||
        dScGame_c::isCurrentStage("F301") || dScGame_c::isCurrentStage("F301_1") ||
        dScGame_c::isCurrentStage("F301_3") || dScGame_c::isCurrentStage("F301_4") ||
        dScGame_c::isCurrentStage("F302")) {
        wind.set(0.5f, 0.0f, -0.5f);
    } else if (dScGame_c::isCurrentStage("F301_2") || dScGame_c::isCurrentStage("F301_6")) {
        wind.set(-0.5f, 0.0f, -0.5f);
    } else if (dScGame_c::isCurrentStage("S300")) {
        wind.set(0.0f, 0.0f, -1.0f);
    }

    const bool enF023 = dScGame_c::isCurrentStage("F023"), enF020 = dScGame_c::isCurrentStage("F020"),
               enB400 = dScGame_c::isCurrentStage("B400");
    for (int i = 0; i < NUM; i++) {
        mVec3_c pos;
        pos = mBasePos[i] + mOffset[i];
        if (enF023) {
            env.sphere_to_cartesian(0.0f, mAngle[i], &wind);
            mAngle[i] += 0.18f;
            pos.y = center.y;
            f32 dist = pos.distance(center);
            height = 3000.0f;
            mOffset[i].x = dist * wind.x;
            mOffset[i].z = dist * wind.z;
            mOffset[i].y = i * -130.0f;
        } else if (enF020) {
            height = -28000.0f;
            mOffset[i].x += wind.x * mSpeed[i];
            mOffset[i].z += wind.z * mSpeed[i];
        } else if (enB400) {
            f32 ratio = i / 300.0f;
            mOffset[i].x += wind.x * mSpeed[i];
            mOffset[i].y += wind.y * mSpeed[i];
            mOffset[i].z += wind.z * mSpeed[i];
            mOffset[i].y = ratio * -9000.0f + -12000.0f;
        } else {
            mOffset[i].x += wind.x * mSpeed[i];
            mOffset[i].y += wind.y * mSpeed[i];
            mOffset[i].z += wind.z * mSpeed[i];
            mOffset[i].y = i * -130.0f;
        }
        mBasePos[i].y = height + 28000.0f;

        if (env.hasWorldOffset()) {
            env.addWorldOffset(mBasePos[i]);
        }

        pos = mBasePos[i] + mOffset[i];
        pos.y = camPos.y;
        f32 distRatio = camPos.distance(pos) / (range * 2.0f);
        if (distRatio > 1.0f) {
            distRatio = 1.0f;
        }
        mScale[i] = fovRatio * (scaleBase + scaleRange * distRatio);

        pos.y = center.y;
        if (!enF023) {
            if (pos.distance(center) > range + range * 0.4f) {
                mBasePos[i].x = center.x;
                mBasePos[i].z = center.z;
                mOffset[i].x = cM::rndFX(range);
                mOffset[i].z = cM::rndFX(range);
                mSpeed[i] = cM::rndF(speedRange) + speedBase;
            } else if (pos.distance(center) > range) {
                mBasePos[i].x = center.x;
                mBasePos[i].z = center.z;
                mVec3_c dir;
                env.get_vectle_calc(&pos, &center, &dir);
                dir.normalize();
                dir.x *= cM::rndF(0.05f) + 1.0f;
                dir.z *= cM::rndF(0.05f) + 1.0f;
                mOffset[i].x = dir.x * range;
                mOffset[i].z = dir.z * range;
                mSpeed[i] = cM::rndF(speedRange) + speedBase;
            }
        }

        // Fade out towards the edge of the cloud field
        pos = mBasePos[i] + mOffset[i];
        pos.y = center.y;
        f32 centerDist = center.distance(pos);
        mAlpha[i] = alpha;
        if (centerDist > range - 1024.0f) {
            if (centerDist >= range) {
                mAlpha[i] = 0;
            } else {
                mAlpha[i] = (range - centerDist) / 1023.0f * mAlpha[i];
            }
        }

        // Fade out in front of the sun
        const mVec3_c &sun = GetInstance()->getField_0x4288();
        mVec3_c sunPos(sun.x, sun.y, sun.z);
        f32 fadeStart = 100.0f;
        f32 fadeEnd = 180.0f;
        if (sunPos.x <= 999999.0f && mAlpha[i] != 0) {
            mVec3_c screenPos;
            if (enF023) {
                mVec3_c worldPos(-75375.0f, 1580.0f, -28588.0f);
                d3d::worldToScreen(sunPos, worldPos);
                if (isnan(sunPos.x) || isnan(sunPos.y) || isnan(sunPos.z)) {
                    sunPos.set(-999999.0f, -999999.0f, -999999.0f);
                }
                fadeStart = 100.0f;
                fadeEnd = 180.0f;
            }

            pos = mBasePos[i] + mOffset[i];
            d3d::worldToScreen(screenPos, pos);
            if (isnan(screenPos.x) || isnan(screenPos.y) || isnan(screenPos.z)) {
                screenPos.set(-999999.0f, -999999.0f, -999999.0f);
            }
            if (screenPos.z <= 0.0f) {
                mAlpha[i] = 0;
            }
            screenPos.z = sunPos.z;
            f32 sunDist = screenPos.distance(sunPos);
            if (sunDist < fadeEnd) {
                if (sunDist <= fadeStart) {
                    mAlpha[i] = 0;
                } else {
                    mAlpha[i] = (sunDist - fadeStart) / (fadeEnd - fadeStart) * mAlpha[i];
                }
            }
        }

        if (enF020) {
            mVec3_c thunderhead(-134500.0f, -11794.0f, -84600.0f);
            if (pos.distance(thunderhead) < 85000.0f) {
                mAlpha[i] = 0;
            }
        }
    }
}

// Una nube delante del ojo: girada, un poco más ancha que alta, y girada otra vez.
static nw4r::math::MTX34 nubeDelante(const mVec3_c &sitio, int giro, int otro, f32 lado) {
    const mAng a(giro), b(otro);
    const f32 c = a.cos() * lado, s = a.sin() * lado, ancho = 1.15f, cb = b.cos(), sb = b.sin();
    nw4r::math::MTX34 m;
    m._00 = c * ancho * cb - s * sb, m._01 = -(c * ancho * sb + s * cb), m._02 = 0.0f, m._03 = sitio.x;
    m._10 = s * ancho * cb + c * sb, m._11 = c * cb - s * ancho * sb, m._12 = 0.0f, m._13 = sitio.y;
    m._20 = 0.0f, m._21 = 0.0f, m._22 = lado, m._23 = sitio.z;
    return m;
}

void dWeatherTag_c::clouds_c::drawOpa() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    mVec3_c camPos = cam->getPosition();
    mVec3_c camTgt = cam->getTarget();
    mVec3_c camDir = camPos - camTgt;
    mColor lightColor = ActorLighting::getLightTev1Color();
    mColor shadeColor = ActorLighting::getLightTev1Color();
    shadeColor.r = shadeColor.r * 0.8f;
    shadeColor.g = shadeColor.g * 0.8f;
    shadeColor.b = shadeColor.b * 0.8f;

    if (dScGame_c::isCurrentStage("B400")) {
        f32 ratioR, ratioG, ratioB;
        if (env.getField_0x38E0() == 0) {
            ratioR = 1800.0f;
            ratioG = 1900.0f;
            ratioB = 2000.0f;
        } else {
            ratioR = 2800.0f;
            ratioG = 2900.0f;
            ratioB = 3000.0f;
        }
        s16 r = ratioR * 0.001f * ActorLighting::getLightTev1Color().r;
        s16 g = ratioG * 0.001f * ActorLighting::getLightTev1Color().g;
        s16 b = ratioB * 0.001f * ActorLighting::getLightTev1Color().b;
        if (r > 0xFF) {
            r = 0xFF;
        }
        if (g > 0xFF) {
            g = 0xFF;
        }
        if (b > 0xFF) {
            b = 0xFF;
        }
        lightColor.r = r;
        lightColor.g = g;
        lightColor.b = b;
        shadeColor.r = lightColor.r * 0.5f;
        shadeColor.g = lightColor.g * 0.5f;
        shadeColor.b = lightColor.b * 0.5f;
    }

    if (field_0x2DD9) {
        EGG::Matrix34f cameraMtx(
            EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
            EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
            EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
            EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
        );
        if (cam != nullptr && (!env.fn_80024770(2) || env.fn_800247A0(2))) {
            static s16 sRot;
            static f32 sPrevAngle;
            { extern unsigned swCieloEdad; static unsigned edad; if (edad != swCieloEdad) edad = swCieloEdad, sRot = 0, sPrevAngle = 0.0f; }
            sRot += 0x80;
            s16 rot = 0;
            f32 angle = cM::atan2f(camDir.x, camDir.z);
            f32 diff = sPrevAngle - angle;
            if (diff < -3.1415927f) {
                diff += 6.2831855f;
            } else if (diff > 3.1415927f) {
                diff -= 6.2831855f;
            }
            if (diff > 0.001f || diff < -0.001f) {
                rot = diff * -7000.0f;
            }
            sPrevAngle = angle;
            cM::atan2f(camDir.y, nw4r::math::FSqrt(camDir.x * camDir.x + camDir.z * camDir.z)); // unused
            // Los 300 cúmulos del cielo, entre su color de luz y el de sombra, desvanecidos cerca de la cámara.
            const EGG::ResTIMG *const images[3] = {field_0x18, field_0x1C, field_0x20};
            const render::Surface *cloud = nullptr;
            // Las tres imágenes se turnan de nube en nube; aquí va cada una seguida, para que salgan juntas.
            for (int n = 0; n < NUM; n++) {
                const int i = n % (NUM / 3) * 3 + n / (NUM / 3);
                if (n % (NUM / 3) == 0) {
                    cloud = con(images[n / (NUM / 3)], kDosColores, mezcla(DepthTested), shadeColor);
                }
                mVec3_c viewPos;
                mVec3_c worldPos(mBasePos[i] + mOffset[i]);
                f32 dy = worldPos.y - camPos.y;

                f32 t = dy / 10000.0f;
                if (t > 1.0f) {
                    t = 1.0f;
                } else if (t < -1.0f) {
                    t = -1.0f;
                }
                if (t > 0.0f) {
                    t = t * t;
                } else {
                    t = t * -t;
                }

                MTXMultVec(*cameraMtx, worldPos, viewPos);
                mRot[i] = mRot[i] + rot * t;
                mColor color = lightColor;
                const f32 profundidad = -viewPos.z;
                f32 fadeStart = 1000.0f;
                f32 fadeEnd = 2000.0f;
                f32 fade;
                if (profundidad < fadeStart) {
                    fade = 0.0f;
                } else if (profundidad > fadeEnd) {
                    fade = 1.0f;
                } else {
                    fade = (profundidad - fadeStart) / (fadeEnd - fadeStart);
                }
                if (fade <= 0.0f) {
                    continue;
                }
                f32 k = (i & 7) / 7.0f * 0.2f + 0.8f;
                f32 a = fade * k;
                color.a = a * mAlpha[i];
                if (color.a != 0) {
                    pon(cloud, nubeDelante(viewPos, mRot[i] + sRot + i * 10, i * 10 - sRot, mScale[i]), color);
                }
            }
        }
    }
}

void dWeatherTag_c::clouds_c::drawXlu() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    dCamera_c *cam = dScGame_c::getCamera();
    mVec3_c camPos = cam->getPosition();
    mVec3_c camTgt = cam->getTarget();
    mVec3_c camDir = camPos - camTgt;
    mColor shadeColor = ActorLighting::getLightTev1Color();
    EGG::Matrix34f cameraMtx(
        EGG::DrawGX::s_cameraMtx._00, EGG::DrawGX::s_cameraMtx._01, EGG::DrawGX::s_cameraMtx._02,
        EGG::DrawGX::s_cameraMtx._03, EGG::DrawGX::s_cameraMtx._10, EGG::DrawGX::s_cameraMtx._11,
        EGG::DrawGX::s_cameraMtx._12, EGG::DrawGX::s_cameraMtx._13, EGG::DrawGX::s_cameraMtx._20,
        EGG::DrawGX::s_cameraMtx._21, EGG::DrawGX::s_cameraMtx._22, EGG::DrawGX::s_cameraMtx._23
    );
    shadeColor.r = shadeColor.r * 0.8f;
    shadeColor.g = shadeColor.g * 0.8f;
    shadeColor.b = shadeColor.b * 0.8f;

    if (field_0x2DD9) {
        if (cam != nullptr && (!env.fn_80024770(2) || env.fn_800247A0(2))) {
            static s16 sRot;
            static f32 sPrevAngle;
            { extern unsigned swCieloEdad; static unsigned edad; if (edad != swCieloEdad) edad = swCieloEdad, sRot = 0, sPrevAngle = 0.0f; }
            sRot += 0x80;
            s16 rot = 0;
            f32 angle = cM::atan2f(camDir.x, camDir.z);
            f32 diff = sPrevAngle - angle;
            if (diff < -3.1415927f) {
                diff += 6.2831855f;
            } else if (diff > 3.1415927f) {
                diff -= 6.2831855f;
            }
            if (diff > 0.001f || diff < -0.001f) {
                rot = diff * -7000.0f;
            }
            sPrevAngle = angle;
            cM::atan2f(camDir.y, nw4r::math::FSqrt(camDir.x * camDir.x + camDir.z * camDir.z)); // unused
            f32 fadeStart = 11000.0f;
            f32 fadeEnd = 12000.0f;
            if ((dScGame_c::isCurrentStage("F020") || dScGame_c::isCurrentStage("F023")) && isAirborne()) {
                fadeStart = 1000.0f;
                fadeEnd = 2000.0f;
            }

            // Los 300 cúmulos del cielo, entre su color de luz y el de sombra, desvanecidos cerca de la cámara.
            const EGG::ResTIMG *const images[3] = {field_0x18, field_0x1C, field_0x20};
            const render::Surface *cloud = nullptr;
            // Las tres imágenes se turnan de nube en nube; aquí va cada una seguida, para que salgan juntas.
            for (int n = 0; n < NUM; n++) {
                const int i = n % (NUM / 3) * 3 + n / (NUM / 3);
                if (n % (NUM / 3) == 0) {
                    cloud = con(images[n / (NUM / 3)], kDosColores, mezcla(DepthTested), shadeColor);
                }
                mVec3_c viewPos;
                mVec3_c worldPos(mBasePos[i] + mOffset[i]);
                f32 dy = worldPos.y - camPos.y;

                f32 t = dy / 10000.0f;
                if (t > 1.0f) {
                    t = 1.0f;
                } else if (t < -1.0f) {
                    t = -1.0f;
                }
                if (t > 0.0f) {
                    t = t * t;
                } else {
                    t = t * -t;
                }

                MTXMultVec(*cameraMtx, worldPos, viewPos);
                mRot[i] = mRot[i] + rot * t;
                mColor color = ActorLighting::getLightTev1Color();
                const f32 profundidad = -viewPos.z;
                f32 fade;
                if (profundidad < fadeStart) {
                    fade = 0.0f;
                } else if (profundidad > fadeEnd) {
                    fade = 1.0f;
                } else {
                    fade = (profundidad - fadeStart) / (fadeEnd - fadeStart);
                }
                if (fade <= 0.0f) {
                    continue;
                }
                f32 k = (i & 7) / 7.0f * 0.2f + 0.8f;
                f32 a = fade * k;
                color.a = a * mAlpha[i];
                if (color.a != 0) {
                    pon(cloud, nubeDelante(viewPos, mRot[i] + sRot + i * 10, i * 10 - sRot, mScale[i]), color);
                }
            }
        }
    }
}

void dWeatherTag_c::initializeState_Wait() {}

void dWeatherTag_c::executeState_Wait() {
    dLightEnv_c &env = dLightEnv_c::GetInstance();
    if (GetInstance() == nullptr) {
        return;
    }

    if (dAcPy_c::GetLinkM()->checkActionFlagsCont(0x400000)) {
        return;
    }

    mMoya.calc();
    mRain.calc();
    mNearCloud.calc();
    mLightning.calc();

    if (!env.getField_0x5D59(9)) {
        mSunFlareStars.calc();
        mMoon.calc();
        mClouds.calc();
    } else {
        dLightEnv_c::GetPInstance()->set0x35B0_i(0.0f);
    }

    if ((dScGame_c::isCurrentStage("F000") || dScGame_c::isCurrentStage("F020") || dScGame_c::isCurrentStage("F023")) &&
        isAirborne()) {
        mMoya.setField_0xB81(1);
    } else {
        mMoya.setField_0xB81(0);
    }
}

void dWeatherTag_c::finalizeState_Wait() {}
