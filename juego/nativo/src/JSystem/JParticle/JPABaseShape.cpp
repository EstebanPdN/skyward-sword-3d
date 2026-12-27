#include "JSystem/JParticle/JPAExTexShape.h"
#include "egg/core/eggHeap.h"
#include "JSystem/JParticle/JPABaseShape.h"
#include "JSystem/JParticle/JPAPen.h"
#include "JSystem/JParticle/JPAParticle.h"
#include "JSystem/JParticle/JPAEmitter.h"
#include "JSystem/JParticle/JPAResourceManager.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "nw4r/math/math_triangular.h"
#include "rvl/MTX.h"
#include "render/hand.hpp"
#include "rvl/GX.h"

void JPASetPointSize(JPAEmitterWorkData* work) {
    JPAPen::setWidth((u8)(25.0f * work->mGlobalPtclScl.x));
}

void JPASetLineWidth(JPAEmitterWorkData* work) {
    JPAPen::setWidth((u8)(25.0f * work->mGlobalPtclScl.x));
}

void JPASetPointSize(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPAPen::setWidth((u8)(ptcl->mParticleScaleX * (25.0f * work->mGlobalPtclScl.x)));
}

void JPASetLineWidth(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPAPen::setWidth((u8)(ptcl->mParticleScaleX * (25.0f * work->mGlobalPtclScl.x)));
}

void JPARegistPrm(JPAEmitterWorkData* work) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor prm = emtr->mPrmClr;
    prm.r = COLOR_MULTI(prm.r, emtr->mGlobalPrmClr.r);
    prm.g = COLOR_MULTI(prm.g, emtr->mGlobalPrmClr.g);
    prm.b = COLOR_MULTI(prm.b, emtr->mGlobalPrmClr.b);
    prm.a = COLOR_MULTI(prm.a, emtr->mGlobalPrmClr.a);
    JPAPen::setPrm(prm);
}

void JPARegistEnv(JPAEmitterWorkData* work) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor env = emtr->mEnvClr;
    env.r = COLOR_MULTI(env.r, emtr->mGlobalEnvClr.r);
    env.g = COLOR_MULTI(env.g, emtr->mGlobalEnvClr.g);
    env.b = COLOR_MULTI(env.b, emtr->mGlobalEnvClr.b);
    JPAPen::setEnv(env);
}

void JPARegistPrmEnv(JPAEmitterWorkData* work) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor prm = emtr->mPrmClr;
    GXColor env = emtr->mEnvClr;
    prm.r = COLOR_MULTI(prm.r, emtr->mGlobalPrmClr.r);
    prm.g = COLOR_MULTI(prm.g, emtr->mGlobalPrmClr.g);
    prm.b = COLOR_MULTI(prm.b, emtr->mGlobalPrmClr.b);
    prm.a = COLOR_MULTI(prm.a, emtr->mGlobalPrmClr.a);
    env.r = COLOR_MULTI(env.r, emtr->mGlobalEnvClr.r);
    env.g = COLOR_MULTI(env.g, emtr->mGlobalEnvClr.g);
    env.b = COLOR_MULTI(env.b, emtr->mGlobalEnvClr.b);
    JPAPen::setPrm(prm);
    JPAPen::setEnv(env);
}

void JPARegistAlpha(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor prm = emtr->mPrmClr;
    prm.r = COLOR_MULTI(prm.r, emtr->mGlobalPrmClr.r);
    prm.g = COLOR_MULTI(prm.g, emtr->mGlobalPrmClr.g);
    prm.b = COLOR_MULTI(prm.b, emtr->mGlobalPrmClr.b);
    prm.a = COLOR_MULTI(prm.a, emtr->mGlobalPrmClr.a);
    prm.a = COLOR_MULTI(prm.a, ptcl->mPrmColorAlphaAnm);
    JPAPen::setPrm(prm);
}

void JPARegistPrmAlpha(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor prm = ptcl->mPrmClr;
    prm.r = COLOR_MULTI(prm.r, emtr->mGlobalPrmClr.r);
    prm.g = COLOR_MULTI(prm.g, emtr->mGlobalPrmClr.g);
    prm.b = COLOR_MULTI(prm.b, emtr->mGlobalPrmClr.b);
    prm.a = COLOR_MULTI(prm.a, emtr->mGlobalPrmClr.a);
    prm.a = COLOR_MULTI(prm.a, ptcl->mPrmColorAlphaAnm);
    JPAPen::setPrm(prm);
}

void JPARegistPrmAlphaEnv(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor prm = ptcl->mPrmClr;
    GXColor env = ptcl->mEnvClr;
    prm.r = COLOR_MULTI(prm.r, emtr->mGlobalPrmClr.r);
    prm.g = COLOR_MULTI(prm.g, emtr->mGlobalPrmClr.g);
    prm.b = COLOR_MULTI(prm.b, emtr->mGlobalPrmClr.b);
    prm.a = COLOR_MULTI(prm.a, emtr->mGlobalPrmClr.a);
    prm.a = COLOR_MULTI(prm.a, ptcl->mPrmColorAlphaAnm);
    env.r = COLOR_MULTI(env.r, emtr->mGlobalEnvClr.r);
    env.g = COLOR_MULTI(env.g, emtr->mGlobalEnvClr.g);
    env.b = COLOR_MULTI(env.b, emtr->mGlobalEnvClr.b);
    JPAPen::setPrm(prm);
    JPAPen::setEnv(env);
}

void JPARegistAlphaEnv(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor prm = emtr->mPrmClr;
    GXColor env = ptcl->mEnvClr;
    prm.r = COLOR_MULTI(prm.r, emtr->mGlobalPrmClr.r);
    prm.g = COLOR_MULTI(prm.g, emtr->mGlobalPrmClr.g);
    prm.b = COLOR_MULTI(prm.b, emtr->mGlobalPrmClr.b);
    prm.a = COLOR_MULTI(prm.a, emtr->mGlobalPrmClr.a);
    prm.a = COLOR_MULTI(prm.a, ptcl->mPrmColorAlphaAnm);
    env.r = COLOR_MULTI(env.r, emtr->mGlobalEnvClr.r);
    env.g = COLOR_MULTI(env.g, emtr->mGlobalEnvClr.g);
    env.b = COLOR_MULTI(env.b, emtr->mGlobalEnvClr.b);
    JPAPen::setPrm(prm);
    JPAPen::setEnv(env);
}

void JPARegistEnv(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPABaseEmitter* emtr = work->mpEmtr;
    GXColor env = ptcl->mEnvClr;
    env.r = COLOR_MULTI(env.r, emtr->mGlobalEnvClr.r);
    env.g = COLOR_MULTI(env.g, emtr->mGlobalEnvClr.g);
    env.b = COLOR_MULTI(env.b, emtr->mGlobalEnvClr.b);
    JPAPen::setEnv(env);
}

void JPACalcClrIdxNormal(JPAEmitterWorkData* work) {
    JPABaseShape* bsp = work->mpRes->getBsp();
    s16 keyFrame;
    if (work->mpEmtr->mTick < bsp->getClrAnmMaxFrm()) {
        keyFrame = work->mpEmtr->mTick;
    } else {
        keyFrame = bsp->getClrAnmMaxFrm();
    }
    work->mClrKeyFrame = keyFrame;
}

void JPACalcClrIdxNormal(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    work->mClrKeyFrame = param_1->mAge < shape->getClrAnmMaxFrm() ? param_1->mAge : shape->getClrAnmMaxFrm();
}

void JPACalcClrIdxRepeat(JPAEmitterWorkData* work) {
    JPABaseShape* shape = work->mpRes->getBsp();
    work->mClrKeyFrame = work->mpEmtr->mTick % (shape->getClrAnmMaxFrm() + 1);
}

void JPACalcClrIdxRepeat(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    s32 r28 = shape->getClrAnmMaxFrm() + 1;
    work->mClrKeyFrame = (param_1->mAge + shape->getClrLoopOfst(param_1->mAnmRandom)) % r28;
}

void JPACalcClrIdxReverse(JPAEmitterWorkData* work) {
    JPABaseShape* shape = work->mpRes->getBsp();
    int maxFrm = shape->getClrAnmMaxFrm();
    u32 div = (work->mpEmtr->mTick / maxFrm) & 1;
    u32 rem = work->mpEmtr->mTick % maxFrm;
    work->mClrKeyFrame = rem + (div) * (maxFrm - rem * 2);
}

void JPACalcClrIdxReverse(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    s32 r29 = param_1->mAge + shape->getClrLoopOfst(param_1->mAnmRandom);
    s32 maxFrm = shape->getClrAnmMaxFrm();
    s32 div = (r29 / maxFrm) & 1;
    s32 rem = r29 % maxFrm;
    work->mClrKeyFrame = rem + (div) * (maxFrm - rem * 2);
}

void JPACalcClrIdxMerge(JPAEmitterWorkData* work) {
    work->mClrKeyFrame = 0;
}

void JPACalcClrIdxMerge(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    s32 maxFrm = shape->getClrAnmMaxFrm() + 1;
    work->mClrKeyFrame = (s32(param_1->mTime * maxFrm) + shape->getClrLoopOfst(param_1->mAnmRandom)) % maxFrm;
}

void JPACalcClrIdxRandom(JPAEmitterWorkData* work) {
    work->mClrKeyFrame = 0;
}

void JPACalcClrIdxRandom(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    work->mClrKeyFrame = shape->getClrLoopOfst(param_1->mAnmRandom) % (shape->getClrAnmMaxFrm() + 1);
}

void JPACalcPrm(JPAEmitterWorkData* work) {
    work->mpRes->getBsp()->getPrmClr(work->mClrKeyFrame, &work->mpEmtr->mPrmClr);
}

void JPACalcPrm(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    work->mpRes->getBsp()->getPrmClr(work->mClrKeyFrame, &ptcl->mPrmClr);
}

void JPACalcEnv(JPAEmitterWorkData* work) {
    work->mpRes->getBsp()->getEnvClr(work->mClrKeyFrame, &work->mpEmtr->mEnvClr);
}

void JPACalcEnv(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    work->mpRes->getBsp()->getEnvClr(work->mClrKeyFrame, &ptcl->mEnvClr);
}

void JPACalcColorCopy(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPABaseEmitter* emtr = work->mpEmtr;
    ptcl->mPrmClr = emtr->mPrmClr;
    ptcl->mEnvClr = emtr->mEnvClr;
}

// Las coordenadas de la imagen a una edad: giradas y escaladas alrededor de su centro.
static void calcTexCrdMtx(const JPABaseShape* shape, f32 age, JPAPen::Mtx23_ out) {
    f32 centerS = 0.5f * (1.0f + shape->getTilingS());
    f32 centerT = 0.5f * (1.0f + shape->getTilingT());
    f32 moveS = (age * shape->getIncTransX()) + shape->getInitTransX();
    f32 moveT = (age * shape->getIncTransY()) + shape->getInitTransY();
    f32 scaleS = (age * shape->getIncScaleX()) + shape->getInitScaleX();
    f32 scaleT = (age * shape->getIncScaleY()) + shape->getInitScaleY();
    s32 rot = (age * shape->getIncRot()) + shape->getInitRot();
    f32 sin = nw4r::math::SinIdx(rot);
    f32 cos = nw4r::math::CosIdx(rot);
    out[0][0] = scaleS * cos;
    out[0][1] = -scaleS * sin;
    out[0][2] = centerS + scaleS * (sin * (centerT + moveT) - cos * (centerS + moveS));
    out[1][0] = scaleT * sin;
    out[1][1] = scaleT * cos;
    out[1][2] = centerT + -scaleT * (sin * (centerS + moveS) + cos * (centerT + moveT));
}

void JPAGenTexCrdMtxIdt(JPAEmitterWorkData*) {
    JPAPen::setScroll(NULL);
}

void JPAGenTexCrdMtxAnm(JPAEmitterWorkData*) {
    // Cada partícula pone la suya: JPALoadCalcTexCrdMtxAnm
}

void JPAGenTexCrdMtxPrj(JPAEmitterWorkData* work) {
    JPAPen::setProjected(work->mPrjMtx);
    JPAPen::setScroll(NULL);
    if (work->mPrjType == 2) {
        JPAGenCalcTexCrdMtxAnm(work);
    }
}

void JPAGenCalcTexCrdMtxAnm(JPAEmitterWorkData* work) {
    JPAPen::Mtx23_ mtx;
    calcTexCrdMtx(work->mpRes->getBsp(), work->mpEmtr->mTick, mtx);
    JPAPen::setScroll(mtx);
}

void JPALoadCalcTexCrdMtxAnm(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPAPen::Mtx23_ mtx;
    calcTexCrdMtx(work->mpRes->getBsp(), ptcl->mAge, mtx);
    JPAPen::setScroll(mtx);
}

void fn_8031A8C0(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    work->mpRes->getEts()->fn_8031DE80(work->mpRes->getBsp(), ptcl->getAge());
}

void JPALoadTex(JPAEmitterWorkData* work) {
    work->mpResMgr->load(work->mpRes->getTexIdx(work->mpRes->getBsp()->getTexIdx()), GX_TEXMAP0);
}

void JPALoadTexAnm(JPAEmitterWorkData* work) {
    work->mpResMgr->load(work->mpRes->getTexIdx(work->mpEmtr->mTexAnmIdx), GX_TEXMAP0);
}

void JPALoadTexAnm(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    work->mpResMgr->load(work->mpRes->getTexIdx(ptcl->mTexAnmIdx), GX_TEXMAP0);
}

void JPACalcTexIdxNormal(JPAEmitterWorkData* work) {
    JPABaseShape* shape = work->mpRes->getBsp();
    work->mpEmtr->mTexAnmIdx = shape->getTexIdx(shape->getTexAnmKeyNum() - 1 < work->mpEmtr->mTick ? shape->getTexAnmKeyNum() - 1 : work->mpEmtr->mTick);
}

void JPACalcTexIdxNormal(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    param_1->mTexAnmIdx = shape->getTexIdx(shape->getTexAnmKeyNum() - 1 < param_1->mAge ? shape->getTexAnmKeyNum() - 1 : param_1->mAge);
}

void JPACalcTexIdxRepeat(JPAEmitterWorkData* work) {
    JPABaseShape* shape = work->mpRes->getBsp();
    work->mpEmtr->mTexAnmIdx = shape->getTexIdx(work->mpEmtr->mTick % shape->getTexAnmKeyNum());
}

void JPACalcTexIdxRepeat(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    param_1->mTexAnmIdx = shape->getTexIdx(
        ((int)shape->getTexLoopOfst(param_1->mAnmRandom) + param_1->mAge)
            % shape->getTexAnmKeyNum());
}

void JPACalcTexIdxReverse(JPAEmitterWorkData* work) {
    JPABaseShape* shape = work->mpRes->getBsp();
    int tick = work->mpEmtr->mTick;
    int keyNum = (int)shape->getTexAnmKeyNum() - 1;
    int div = tick / keyNum & 1;
    int rem = tick % keyNum;
    work->mpEmtr->mTexAnmIdx = shape->getTexIdx(rem + div * (keyNum - rem * 2));
}

void JPACalcTexIdxReverse(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    s32 tick = shape->getTexLoopOfst(param_1->mAnmRandom) + param_1->mAge;
    int keyNum = (int)shape->getTexAnmKeyNum() - 1;
    int div = tick / keyNum & 1;
    int rem = tick % keyNum;
    param_1->mTexAnmIdx = shape->getTexIdx(rem + div * (keyNum - rem * 2));
}

void JPACalcTexIdxMerge(JPAEmitterWorkData* work) {
    work->mpEmtr->mTexAnmIdx = work->mpRes->getBsp()->getTexIdx();
}

void JPACalcTexIdxMerge(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    s32 maxFrm = shape->getTexAnmKeyNum();
    param_1->mTexAnmIdx = shape->getTexIdx((s32(maxFrm * param_1->mTime) + shape->getTexLoopOfst(param_1->mAnmRandom)) % maxFrm);
}

void JPACalcTexIdxRandom(JPAEmitterWorkData* work) {
    work->mpEmtr->mTexAnmIdx = work->mpRes->getBsp()->getTexIdx();
}

void JPACalcTexIdxRandom(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    JPABaseShape* shape = work->mpRes->getBsp();
    param_1->mTexAnmIdx = shape->getTexIdx(((int)shape->getTexLoopOfst(param_1->mAnmRandom))
        % shape->getTexAnmKeyNum());
}

void JPALoadPosMtxCam(JPAEmitterWorkData*) {
    // Las líneas y los puntos pasan ellos solos al ojo
}

void JPADrawBillboard(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f local_48;
    MTXMultVec(work->mPosCamMtx, param_1->mPosition, local_48);
    Mtx local_38;
    local_38[0][0] = work->mGlobalPtclScl.x * param_1->mParticleScaleX;
    local_38[0][3] = local_48.x;
    local_38[1][1] = work->mGlobalPtclScl.y * param_1->mParticleScaleY;
    local_38[1][3] = local_48.y;
    local_38[2][2] = 1.0f;
    local_38[2][3] = local_48.z;
    local_38[0][1] = local_38[0][2] = local_38[1][0] = local_38[1][2] = local_38[2][0] = local_38[2][1] = 0.0f;
    JPAPen::drawShape(local_38);
}

void JPADrawRotBillboard(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f local_48;
    MTXMultVec(work->mPosCamMtx, param_1->mPosition, local_48);
    f32 sinRot = nw4r::math::SinIdx((s16)param_1->mRotateAngle);
    f32 cosRot = nw4r::math::CosIdx((s16)param_1->mRotateAngle);
    f32 particleX = work->mGlobalPtclScl.x * param_1->mParticleScaleX;
    f32 particleY = work->mGlobalPtclScl.y * param_1->mParticleScaleY;

    Mtx local_38;
    local_38[0][0] = cosRot * particleX;
    local_38[0][1] = -sinRot * particleY;
    local_38[0][3] = local_48.x;
    local_38[1][0] = sinRot * particleX;
    local_38[1][1] = cosRot * particleY;
    local_38[1][3] = local_48.y;
    local_38[2][2] = 1.0f;
    local_38[2][3] = local_48.z;
    local_38[0][2] = local_38[1][2] = local_38[2][0] = local_38[2][1] = 0.0f;
    JPAPen::drawShape(local_38);
}

void JPADrawYBillboard(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f local_48;
    MTXMultVec(work->mPosCamMtx, param_1->mPosition, local_48);
    Mtx local_38;
    f32 particleX = work->mGlobalPtclScl.x * param_1->mParticleScaleX;
    f32 particleY = work->mGlobalPtclScl.y * param_1->mParticleScaleY;
    local_38[0][0] = particleX;
    local_38[0][3] = local_48.x;
    local_38[1][1] = work->mYBBCamMtx[1][1] * particleY;
    local_38[1][2] = work->mYBBCamMtx[1][2];
    local_38[1][3] = local_48.y;
    local_38[2][1] = work->mYBBCamMtx[2][1] * particleY;
    local_38[2][2] = work->mYBBCamMtx[2][2];
    local_38[2][3] = local_48.z;
    local_38[0][1] = local_38[0][2] = local_38[1][0] = local_38[2][0] = 0.0f;
    JPAPen::drawShape(local_38);
}

void JPADrawRotYBillboard(JPAEmitterWorkData* work, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f local_48;
    MTXMultVec(work->mPosCamMtx, param_1->mPosition, local_48);
    f32 sinRot = nw4r::math::SinIdx((s16)param_1->mRotateAngle);
    f32 cosRot = nw4r::math::CosIdx((s16)param_1->mRotateAngle);
    Mtx local_38;
    f32 particleX = work->mGlobalPtclScl.x * param_1->mParticleScaleX;
    f32 particleY = work->mGlobalPtclScl.y * param_1->mParticleScaleY;
    f32 local_98 = (float)(sinRot * particleX);
    f32 local_94 = (float)(cosRot * particleY);
    f32 local_90 = work->mYBBCamMtx[1][1];
    f32 fVar1 = work->mYBBCamMtx[2][1];
    local_38[0][0] = (float)(cosRot * particleX);
    local_38[0][1] = (float)(-sinRot * particleY);
    local_38[0][2] = 0.0f;
    local_38[0][3] = local_48.x;
    local_38[1][0] = local_98 * local_90;
    local_38[1][1] = local_94 * local_90;
    local_38[1][2] = -fVar1;
    local_38[1][3] = local_48.y;
    local_38[2][0] = local_98 * fVar1;
    local_38[2][1] = local_94 * fVar1;
    local_38[2][2] = local_90;
    local_38[2][3] = local_48.z;
    JPAPen::drawShape(local_38);
}

void dirTypeVel(JPAEmitterWorkData const* work, JPABaseParticle const* param_1,
                    EGG::Vector3f* param_2) {
    param_1->getVelVec(param_2);
}

void dirTypePos(JPAEmitterWorkData const* work, JPABaseParticle const* param_1,
                    EGG::Vector3f* param_2) {
    param_1->getLocalPosition(param_2);
}

void dirTypePosInv(JPAEmitterWorkData const* work, JPABaseParticle const* param_1,
                    EGG::Vector3f* param_2) {
    param_1->getLocalPosition(param_2);
    *param_2 = param_2->negated();
}

void dirTypeEmtrDir(JPAEmitterWorkData const* work, JPABaseParticle const* param_1,
                    EGG::Vector3f* param_2) {
    param_2->set(work->mGlobalEmtrDir);
}

void dirTypePrevPtcl(JPAEmitterWorkData const* work, JPABaseParticle const* param_1,
                    EGG::Vector3f* param_2) {
    EGG::Vector3f aTStack_24;
    param_1->getGlobalPosition(&aTStack_24);

    if (work->mpCurNode->getPrev() != work->mpAlivePtcl->getEnd()) {
        work->mpCurNode->getPrev()->getObject()->getGlobalPosition(param_2);
    } else {
        work->mpEmtr->calcEmitterGlobalPosition(param_2);
    }
    *param_2 -= aTStack_24;
}

static void rotTypeY(f32 param_0, f32 param_1, Mtx& param_2) {
    param_2[0][0] = param_1;
    param_2[0][1] = 0.0f;
    param_2[0][2] = -param_0;
    param_2[0][3] = 0.0f;
    param_2[1][0] = 0.0f;
    param_2[1][1] = 1.0f;
    param_2[1][2] = 0.0f;
    param_2[1][3] = 0.0f;
    param_2[2][0] = param_0;
    param_2[2][1] = 0.0f;
    param_2[2][2] = param_1;
    param_2[2][3] = 0.0f;
}

static void rotTypeX(f32 param_0, f32 param_1, Mtx& param_2) {
    param_2[0][0] = 1.0f;
    param_2[0][1] = 0.0f;
    param_2[0][2] = 0.0f;
    param_2[0][3] = 0.0f;
    param_2[1][0] = 0.0f;
    param_2[1][1] = param_1;
    param_2[1][2] = -param_0;
    param_2[1][3] = 0.0f;
    param_2[2][0] = 0.0f;
    param_2[2][1] = param_0;
    param_2[2][2] = param_1;
    param_2[2][3] = 0.0f;
}

static void rotTypeZ(f32 param_0, f32 param_1, Mtx& param_2) {
    param_2[0][0] = param_1;
    param_2[0][1] = -param_0;
    param_2[0][2] = 0.0f;
    param_2[0][3] = 0.0f;
    param_2[1][0] = param_0;
    param_2[1][1] = param_1;
    param_2[1][2] = 0.0f;
    param_2[1][3] = 0.0f;
    param_2[2][0] = 0.0f;
    param_2[2][1] = 0.0f;
    param_2[2][2] = 1.0f;
    param_2[2][3] = 0.0f;
}

static void rotTypeXYZ(f32 param_0, f32 param_1, Mtx& param_2) {
    f32 f3;
    f32 fVar1;
    f32 fVar2;
    f32 f4;
    f32 tmp;

    
    f3 = 0.33333298563957214f * (1.0f - param_1);
    tmp = 0.5773500204086304f * param_0;
    f4 = f3 + tmp;
    fVar1 =  f3 - tmp;
    fVar2 = f3 + param_1;
    param_2[0][0] = fVar2;
    param_2[0][1] = fVar1;
    param_2[0][2] = f4;
    param_2[0][3] = 0.0f;
    param_2[1][0] = f4;
    param_2[1][1] = fVar2;
    param_2[1][2] = fVar1;
    param_2[1][3] = 0.0f;
    param_2[2][0] = fVar1;
    param_2[2][1] = f4;
    param_2[2][2] = fVar2;
    param_2[2][3] = 0.0f;
}

static void basePlaneTypeXY(MtxP param_0, f32 param_1, f32 param_2) {
    param_0[0][0] *= param_1;
    param_0[1][0] *= param_1;
    param_0[2][0] *= param_1;
    param_0[0][1] *= param_2;
    param_0[1][1] *= param_2;
    param_0[2][1] *= param_2;
}

static void basePlaneTypeXZ(MtxP param_0, f32 param_1, f32 param_2) {
    param_0[0][0] *= param_1;
    param_0[1][0] *= param_1;
    param_0[2][0] *= param_1;
    param_0[0][2] *= param_2;
    param_0[1][2] *= param_2;
    param_0[2][2] *= param_2;
}

static void basePlaneTypeX(MtxP param_0, f32 param_1, f32 param_2) {
    param_0[0][0] *= param_1;
    param_0[1][0] *= param_1;
    param_0[2][0] *= param_1;
    param_0[0][1] *= param_2;
    param_0[1][1] *= param_2;
    param_0[2][1] *= param_2;
    param_0[0][2] *= param_1;
    param_0[1][2] *= param_1;
    param_0[2][2] *= param_1;
}

typedef void (*dirTypeFunc)(JPAEmitterWorkData const*, JPABaseParticle const*,
                            EGG::Vector3f*);
static dirTypeFunc p_direction[5] = {
    dirTypeVel, dirTypePos, dirTypePosInv,
    dirTypeEmtrDir, dirTypePrevPtcl,
};

typedef void (*rotTypeFunc)(f32, f32, Mtx&);
#pragma push
#pragma force_active on
static rotTypeFunc p_rot[5] = {
    rotTypeY,   rotTypeX, rotTypeZ,
    rotTypeXYZ, rotTypeY,
};
#pragma pop


typedef void (*planeFunc)(MtxP, f32, f32);

static planeFunc p_plane[3] = {
    basePlaneTypeXY,
    basePlaneTypeXZ,
    basePlaneTypeX,
};

void JPADrawDirection(JPAEmitterWorkData* param_0, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f local_6c;
    EGG::Vector3f local_78;
    p_direction[param_0->mDirType](param_0, param_1, &local_6c);

    if (local_6c.isZero()) {
        return;
    }

    local_6c.normalise();
    local_78 = param_1->mBaseAxis.cross(local_6c);

    if (local_78.isZero()) {
        return;
    }

    local_78.normalise();
    param_1->mBaseAxis = local_6c.cross(local_78);
    param_1->mBaseAxis.normalise();
    Mtx local_60;
    f32 fVar1 = param_0->mGlobalPtclScl.x * param_1->mParticleScaleX;
    f32 fVar2 = param_0->mGlobalPtclScl.y * param_1->mParticleScaleY;
    local_60[0][0] = param_1->mBaseAxis.x;
    local_60[0][1] = local_6c.x;
    local_60[0][2] = local_78.x;
    local_60[0][3] = param_1->mPosition.x;
    local_60[1][0] = param_1->mBaseAxis.y;
    local_60[1][1] = local_6c.y;
    local_60[1][2] = local_78.y;
    local_60[1][3] = param_1->mPosition.y;
    local_60[2][0] = param_1->mBaseAxis.z;
    local_60[2][1] = local_6c.z;
    local_60[2][2] = local_78.z;
    local_60[2][3] = param_1->mPosition.z;
    p_plane[param_0->mPlaneType](local_60, fVar1, fVar2);
    MTXConcat(param_0->mPosCamMtx, local_60, local_60);
    JPAPen::drawShape(local_60);
}

void JPADrawRotDirection(JPAEmitterWorkData* param_0, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    f32 sinRot = nw4r::math::SinIdx((s16)param_1->mRotateAngle);
    f32 cosRot = nw4r::math::CosIdx((s16)param_1->mRotateAngle);
    EGG::Vector3f local_6c;
    EGG::Vector3f local_78;
    p_direction[param_0->mDirType](param_0, param_1, &local_6c);

    if (local_6c.isZero()) {
        return;
    }

    local_6c.normalise();
    local_78 = param_1->mBaseAxis.cross(local_6c);

    if (local_78.isZero()) {
        return;
    }

    local_78.normalise();
    param_1->mBaseAxis = local_6c.cross(local_78);
    param_1->mBaseAxis.normalise();
    f32 particleX = param_0->mGlobalPtclScl.x * param_1->mParticleScaleX;
    f32 particleY = param_0->mGlobalPtclScl.y * param_1->mParticleScaleY;
    Mtx auStack_80;
    Mtx local_60;
    p_rot[param_0->mRotType](sinRot, cosRot, auStack_80);
    p_plane[param_0->mPlaneType](auStack_80, particleX, particleY);
    local_60[0][0] = param_1->mBaseAxis.x;
    local_60[0][1] = local_6c.x;
    local_60[0][2] = local_78.x;
    local_60[0][3] = param_1->mPosition.x;
    local_60[1][0] = param_1->mBaseAxis.y;
    local_60[1][1] = local_6c.y;
    local_60[1][2] = local_78.y;
    local_60[1][3] = param_1->mPosition.y;
    local_60[2][0] = param_1->mBaseAxis.z;
    local_60[2][1] = local_6c.z;
    local_60[2][2] = local_78.z;
    local_60[2][3] = param_1->mPosition.z;
    MTXConcat(local_60, auStack_80, auStack_80);
    MTXConcat(param_0->mPosCamMtx, auStack_80, local_60);
    JPAPen::drawShape(local_60);
}

void JPADrawDBillboard(JPAEmitterWorkData* param_0, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f local_70;
    p_direction[param_0->mDirType](param_0, param_1, &local_70);
    EGG::Vector3f aTStack_7c(param_0->mPosCamMtx[2][0], param_0->mPosCamMtx[2][1], param_0->mPosCamMtx[2][2]);
    local_70 = local_70.cross(aTStack_7c);

    if (local_70.isZero()) {
        return;
    }

    local_70.normalise();
    MTXMultVecSR(param_0->mPosCamMtx, local_70, local_70);
    EGG::Vector3f local_88;
    MTXMultVec(param_0->mPosCamMtx, param_1->mPosition, local_88);
    f32 particleX = param_0->mGlobalPtclScl.x * param_1->mParticleScaleX;
    f32 particleY = param_0->mGlobalPtclScl.y * param_1->mParticleScaleY;
    Mtx local_60;
    local_60[0][0] = local_70.x * particleX;
    local_60[0][1] = -local_70.y * particleY;
    local_60[0][3] = local_88.x;
    local_60[1][0] = local_70.y * particleX;
    local_60[1][1] = local_70.x * particleY;
    local_60[1][3] = local_88.y;
    local_60[2][2] = 1.0f;
    local_60[2][3] = local_88.z;
    local_60[0][2] = local_60[1][2] = local_60[2][0] = local_60[2][1] = 0.0f;
    JPAPen::drawShape(local_60);
}

void JPADrawRotation(JPAEmitterWorkData* param_0, JPABaseParticle* param_1) {
    if (param_1->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    f32 sinRot = nw4r::math::SinIdx((s16)param_1->mRotateAngle);
    f32 cosRot = nw4r::math::CosIdx((s16)param_1->mRotateAngle);
    f32 particleX = param_0->mGlobalPtclScl.x * param_1->mParticleScaleX;
    f32 particleY = param_0->mGlobalPtclScl.y * param_1->mParticleScaleY;
    Mtx auStack_88;
    p_rot[param_0->mRotType](sinRot, cosRot, auStack_88);
    p_plane[param_0->mPlaneType](auStack_88, particleX, particleY);
    auStack_88[0][3] = param_1->mPosition.x;
    auStack_88[1][3] = param_1->mPosition.y;
    auStack_88[2][3] = param_1->mPosition.z;
    MTXConcat(param_0->mPosCamMtx, auStack_88, auStack_88);
    JPAPen::drawShape(auStack_88);
}

void JPADrawPoint(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    if (ptcl->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f pos;
    MTXMultVec(work->mPosCamMtx, ptcl->mPosition, pos);
    JPAPen::drawPoint(pos);
}

void JPADrawLine(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    if (ptcl->checkStatus(JPAPtclStts_Invisible)) {
        return;
    }

    EGG::Vector3f end;
    ptcl->getVelVec(&end);

    if (end.isZero()) {
        return;
    }

    end.setLength(work->mGlobalPtclScl.y * (25.0f * ptcl->mParticleScaleY));
    end = ptcl->mPosition - end;
    EGG::Vector3f start;
    MTXMultVec(work->mPosCamMtx, ptcl->mPosition, start);
    MTXMultVec(work->mPosCamMtx, end, end);
    JPAPen::drawLine(start, end);
}

JPANode<JPABaseParticle>* getNext(JPANode<JPABaseParticle>* param_0) {
    return param_0->getNext();
}

JPANode<JPABaseParticle>* getPrev(JPANode<JPABaseParticle>* param_0) {
    return param_0->getPrev();
}

typedef JPANode<JPABaseParticle>* (*getNodeFunc)(JPANode<JPABaseParticle>*);

void fn_8031C2C0(JPAEmitterWorkData* work) {
    work->mpRes->getEts()->fn_8031DE80(work->mpRes->getBsp(), work->mpEmtr->getAge());
}

// Una tira a lo largo de las partículas. `across`: la segunda de las cruzadas, girada un cuarto y con la otra medida.
static void drawStripe(JPAEmitterWorkData* work, bool across) {
    JPABaseShape* shape = work->mpRes->getBsp();
    u32 ptcl_num = work->mpAlivePtcl->getNum();
    if (ptcl_num < 2) {
        return;
    }

    f32 coord = 0.0f;
    f32 step = 1.0f / (ptcl_num - 1.0f);
    f32 pivot = across ? work->mPivot.y : work->mPivot.x;
    f32 size = 25.0f * (across ? work->mGlobalPtclScl.y : work->mGlobalPtclScl.x);
    f32 left_size = (1.0f + pivot) * size;
    f32 right_size = (1.0f - pivot) * size;
    JPANode<JPABaseParticle>* node = NULL;
    getNodeFunc node_func = NULL;
    if (shape->isDrawFwdAhead()) {
        node = work->mpAlivePtcl->getLast();
        node_func = getPrev;
        coord = 1.0f;
        step = -step;
    } else {
        node = work->mpAlivePtcl->getFirst();
        node_func = getNext;
    }

    JPAPen::Band band;
    for (; node != work->mpAlivePtcl->getEnd(); node = node_func(node), coord += step) {
        work->mpCurNode = node;
        JPABaseParticle* particle = node->getObject();
        f32 sin = nw4r::math::SinIdx((s16)particle->mRotateAngle);
        f32 cos = nw4r::math::CosIdx((s16)particle->mRotateAngle);
        f32 scale = particle->mParticleScaleX;
        if (across) {
            f32 old = sin;
            sin = cos;
            cos = -old;
            scale = particle->mParticleScaleY;
        }
        EGG::Vector3f dir;
        p_direction[work->mDirType](work, particle, &dir);
        if (dir.isZero()) {
            dir.set(0.0f, 1.0f, 0.0f);
        } else {
            dir.normalise();
        }
        EGG::Vector3f side = particle->mBaseAxis.cross(dir);
        if (side.isZero()) {
            side.set(1.0f, 0.0f, 0.0f);
        } else {
            side.normalise();
        }
        particle->mBaseAxis = dir.cross(side);
        particle->mBaseAxis.normalise();

        const EGG::Vector3f& pos = particle->mPosition;
        const EGG::Vector3f& base = particle->mBaseAxis;
        // Lo que mide un paso a lo ancho: el eje de lado y el de la base, según el giro
        EGG::Vector3f wide(side.x * cos + base.x * sin, side.y * cos + base.y * sin, side.z * cos + base.z * sin);
        f32 l = -scale * left_size, r = scale * right_size;
        EGG::Vector3f left(pos.x + wide.x * l, pos.y + wide.y * l, pos.z + wide.z * l);
        EGG::Vector3f right(pos.x + wide.x * r, pos.y + wide.y * r, pos.z + wide.z * r);
        MTXMultVec(work->mPosCamMtx, left, left);
        MTXMultVec(work->mPosCamMtx, right, right);
        band.add(left, right, coord);
    }
}

void JPADrawStripe(JPAEmitterWorkData* work) {
    drawStripe(work, false);
}

void JPADrawStripeX(JPAEmitterWorkData* work) {
    drawStripe(work, false);
    drawStripe(work, true);
}

void JPADrawEmitterCallBackB(JPAEmitterWorkData* work) {
    JPABaseEmitter* emtr = work->mpEmtr;
    if (emtr->mpEmtrCallBack == NULL) {
        return;
    }

    emtr->mpEmtrCallBack->draw(emtr);
    JPAPen::lost();
}

void JPADrawParticleCallBack(JPAEmitterWorkData* work, JPABaseParticle* ptcl) {
    JPABaseEmitter* emtr = work->mpEmtr;
    if (emtr->mpPtclCallBack == NULL) {
        return;
    }

    emtr->mpPtclCallBack->draw(emtr, ptcl);
    JPAPen::lost();
}

static void makeColorTable(GXColor** o_color_table, JPAClrAnmKeyData const* i_data, u8 param_2,
                           s16 i_size, EGG::Heap* i_heap) {
    // The TP code didn't match, the MKDD version helps here
    void* p_clr_tbl = i_heap->alloc((i_size + 1) * 4, 4);
#define color_table ((GXColor *)p_clr_tbl)
    f32 r_step, g_step, b_step, a_step;
    r_step = g_step = b_step = a_step = 0.0f;

    f32 diff_r, diff_g, diff_b, diff_a;
    f32 r, g, b, a;
    diff_r = r = i_data[0].color.r;
    diff_g = g = i_data[0].color.g;
    diff_b = b = i_data[0].color.b;
    diff_a = a = i_data[0].color.a;
    f32 base_step = 0.0f;
    int j = 0;
    for (s16 i = 0; i < i_size + 1; i++) {
        if (i == i_data[j].index) {
            color_table[i] = i_data[j].color;
            r = i_data[j].color.r;
            g = i_data[j].color.g;
            b = i_data[j].color.b;
            a = i_data[j].color.a;
            j++;
            if (j < param_2) {
                diff_r = i_data[j].color.r;
                diff_g = i_data[j].color.g;
                diff_b = i_data[j].color.b;
                diff_a = i_data[j].color.a;
                base_step = 1.0f / (i_data[j].index - i_data[j - 1].index);

                r_step = base_step * (diff_r - r);
                g_step = base_step * (diff_g - g);
                b_step = base_step * (diff_b - b);
                a_step = base_step * (diff_a - a);
            } else {
                r_step = g_step = b_step = a_step = 0.0f;
            }
        } else {
            r += r_step;
            color_table[i].r = r;
            g += g_step;
            color_table[i].g = g;
            b += b_step;
            color_table[i].b = b;
            a += a_step;
            color_table[i].a = a;
        }
    }
    *o_color_table = color_table;
}

// ---- Lo que pasa con cada píxel, como lo quiere la PICA ----

// Una sola comparación con un número donde la Wii tenía dos: la que acierta en más de los 256 alfas. En casi todos los
// recursos la segunda no cambia nada.
static u32 alphaTest(u8 config, u8 ref0, u8 ref1) {
    const u32 cmp0 = config & 7, op = config >> 3 & 3, cmp1 = config >> 5 & 7;
    if (cmp0 == 7 && (op == 1 || (cmp1 == 7 && op != 2))) {
        return native::alphaWord(native::Compare::Always, 0);
    }
    struct Passes {
        static bool one(u32 cmp, u32 a, u32 ref) { // JPABaseShape: nunca, <, <=, ==, !=, >=, >, siempre
            switch (cmp) {
                case 0: return false;
                case 1: return a < ref;
                case 2: return a <= ref;
                case 3: return a == ref;
                case 4: return a != ref;
                case 5: return a >= ref;
                case 6: return a > ref;
                default: return true;
            }
        }
    };
    u32 count = 0, first = 256, last = 0, above[257], n = 0;
    bool passes[256];
    for (u32 a = 0; a < 256; a++) {
        const bool x = Passes::one(cmp0, a, ref0), y = Passes::one(cmp1, a, ref1);
        passes[a] = op == 0 ? x && y : op == 1 ? x || y : op == 2 ? x != y : x == y;
        if (passes[a]) {
            count++;
            last = a;
            if (first == 256) first = a;
        }
        above[a] = n;                              // Cuántos pasan por debajo de este
        n += passes[a];
    }
    above[256] = n;
    if (count == 256) return native::alphaWord(native::Compare::Always, 0);
    if (count == 0) return native::alphaWord(native::Compare::Never, 0);
    // Desde un alfa hacia arriba o hacia abajo: con cuántos se equivoca
    u32 best = native::alphaWord(native::Compare::GreaterEqual, first), wrong = 257;
    for (u32 a = 0; a < 256; a++) {
        const u32 up = above[a] + ((256 - a) - (count - above[a]));
        const u32 down = (a + 1 - above[a + 1]) + (count - above[a + 1]);
        if (up < wrong) wrong = up, best = native::alphaWord(native::Compare::GreaterEqual, a);
        if (down < wrong) wrong = down, best = native::alphaWord(native::Compare::LessEqual, a);
    }
    return best;
}

JPABaseShape::JPABaseShape(u8 const* pData, EGG::Heap* pHeap) {
    pBsd = (const JPABaseShapeData*)pData;
    mAlphaTest = alphaTest(pBsd->mAlphaCompareCfg, pBsd->mAlphaRef0, pBsd->mAlphaRef1);

    if (isTexCrdAnm()) {
        mpTexCrdMtxAnmTbl = (const void*)(pData + sizeof(JPABaseShapeData));
    } else {
        mpTexCrdMtxAnmTbl = NULL;
    }

    if (isTexAnm()) {
        JUT_ASSERT(1698, pBsd->texAnmKeyNum != 0);
        u32 offs = sizeof(JPABaseShapeData);
        if (isTexCrdAnm()) {
            offs += 0x28;
        }
        mpTexIdxAnimTbl = (const u8*)(pData + offs);
    } else {
        mpTexIdxAnimTbl = NULL;
    }

    if (isPrmAnm()) {
        JUT_ASSERT(1707, pBsd->prmAnmKeyNum != 0);
        JPAClrAnmKeyData* anmKeyData = (JPAClrAnmKeyData*)(pData + pBsd->mClrPrmAnmOffset);
        makeColorTable(&mpPrmClrAnmTbl, anmKeyData,
                       pBsd->prmAnmKeyNum, pBsd->mClrAnmFrmMax, pHeap);
    } else {
        mpPrmClrAnmTbl = NULL;
    }

    if (isEnvAnm()) {
        JUT_ASSERT(1716, pBsd->envAnmKeyNum != 0);
        JPAClrAnmKeyData* anmKeyData = (JPAClrAnmKeyData*)(pData + pBsd->mClrEnvAnmOffset);
        makeColorTable(&mpEnvClrAnmTbl, anmKeyData,
                       pBsd->envAnmKeyNum, pBsd->mClrAnmFrmMax, pHeap);
    } else {
        mpEnvClrAnmTbl = NULL;
    }
}

native::PixelState JPABaseShape::getPixelState() const {
    using native::Factor;
    using native::Compare;
    // Los dos juegos de factores dicen «el otro color»: el de la pantalla para el dibujo y al revés
    static const Factor source[16] = {
        Factor::Zero, Factor::One, Factor::Destination, Factor::OneMinusDestination, Factor::Destination, Factor::OneMinusDestination,
        Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha,
    };
    static const Factor destination[16] = {
        Factor::Zero, Factor::One, Factor::Source, Factor::OneMinusSource, Factor::Source, Factor::OneMinusSource,
        Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::DestinationAlpha, Factor::OneMinusDestinationAlpha,
    };
    static const Compare nearer[8] = { // La profundidad de la PICA crece hacia el ojo
        Compare::Never, Compare::Greater, Compare::GreaterEqual, Compare::Equal, Compare::NotEqual, Compare::LessEqual, Compare::Less, Compare::Always,
    };
    const u32 mode = pBsd->mBlendModeCfg & 3;
    render::hand::Blend blend = render::hand::Opaque;
    if (mode == 1) {
        blend.source = source[(pBsd->mBlendModeCfg >> 2) & 0x0F];
        blend.destination = destination[(pBsd->mBlendModeCfg >> 6) & 0x0F];
    } else if (mode == 3) {
        blend = render::hand::Added;
    }
    render::hand::Depth depth = render::hand::NoDepth;
    if (pBsd->mZModeCfg & 1) {
        depth.compare = nearer[(pBsd->mZModeCfg >> 1) & 7];
        depth.writes = (pBsd->mZModeCfg >> 4) & 1;
    }
    native::PixelState p = render::hand::pixels(blend, depth, native::Cull::None, mAlphaTest);
    if (mode == 3) {
        p.blend |= 2u | 2u << 8;                   // La pantalla menos el dibujo
    } else if (mode == 2 && (pBsd->mBlendModeCfg >> 10 & 0x0F) == 4) {
        p.depth &= ~(native::kWriteColor | native::kWriteAlpha); // No toca el color
    }
    return p;
}
