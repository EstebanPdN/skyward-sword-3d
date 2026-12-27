
#include "toBeSorted/d_blend_mdl.h"

#include "c/c_lib.h"
#include "c/c_math.h"
#include "common.h"
#include "d/col/bg/d_bg_s.h"
#include "d/d_light_env.h"
#include "egg/gfx/eggDrawGX.h"
#include "egg/gfx/eggLightManager.h"
#include "egg/gfx/eggStateGX.h"
#include "m/m3d/m3d.h"
#include "m/m3d/m_proc.h"
#include "m/m_mtx.h"
#include "nw4r/g3d/g3d_draw1mat1shp.h"
#include "nw4r/g3d/g3d_scnobj.h"
#include "nw4r/g3d/g3d_state.h"
#include "nw4r/g3d/res/g3d_resmat.h"
#include "nw4r/g3d/res/g3d_resshp.h"
#include "nw4r/math/math_types.h"
#include "port/dibujo.hpp"
#include "port/ojo.hpp"
#include "render/hand.hpp"
#include "rvl/GX/GXLight.h"
#include "rvl/GX/GXTev.h"
#include "rvl/GX/GXTypes.h"
#include "rvl/MTX/mtx.h"
#include "rvl/VI.h"
#include "sized_string.h"
#include "toBeSorted/time_proc.h"


bool dShpProcBase_c::init(nw4r::g3d::ResMat mat, nw4r::g3d::ResShp shp, s32 count, bool xlu, u32 *pSize) {
    mCount = count;
    mpFlags = new bool[count];
    if (mpFlags == nullptr) {
        return false;
    }

    if (pSize != nullptr) {
        *pSize += count * sizeof(bool);
    }
    for (s32 i = 0; i < mCount; i++) {
        mpFlags[i] = 0;
    }
    mMat = mat;
    mShp = shp;
    if (xlu) {
        setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);
    } else {
        setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, true);
    }
    return true;
}

// Las luces van con el material: draw()
void dShpProcBase_c::setupLight() {}

// El material de las formas que vienen después, con los colores que la escena da a los personajes en ese sitio.
void dShpProcBase_c::draw(mVec3_c *pos) {
    GXColor color, konst;
    port::dibujo::Tinte tinte = {nullptr, nullptr, mLightSetId, nullptr};
    if (!field_0x2C) {
        u32 code = 0xFF;
        if (pos != nullptr) {
            pos->y += 100.0f;
            code = dBgS::GetInstance()->GetLightingCode(pos);
        }
        if (code != 0) {
            color = ActorLighting::getLightTev0Color();
            konst = ActorLighting::getLightTevKColor();
        } else {
            dLightEnv_c &mgr = dLightEnv_c::GetInstance();
            color = mgr.GetCurrentSpf().mActorPalette.mDarkLightClr;
            konst = mgr.GetCurrentSpf().mActorPalette.mDarkShadowClr;
        }
        tinte.color = &color;
        tinte.konst = &konst;
    }
    port::dibujo::carga(mMat, mShp, tinte);
}

void dShpProcBase_c::setResMat(nw4r::g3d::ResMat mat) {
    mMat = mat;
}

void dShpProcBase_c::setAllFlags() {
    for (s32 idx = 0; idx < mCount; idx++) {
        mpFlags[idx] = 1;
    }
}

void dShpProcBase_c::doEntry(s32 lightSetId) {
    mLightSetId = lightSetId;
    entry();
}

// NONMATCHING - dos addi de argumentos intercambiados
void dShpProcBase_c::fn_8001E740(GXTevRegID reg, const GXColor &color) {
    mMat.GetResMatTevColor().GXSetTevColor(reg, color);
}

bool dShpProc2_c::create(
    nw4r::g3d::ResMat mat, nw4r::g3d::ResShp shp, s32 count, mHeapAllocator_c *alloc, bool xlu, u32 *pSize
) {
    if (!m3d::proc_c::create(alloc, pSize)) {
        return false;
    }
    if (!init(mat, shp, count, xlu, pSize)) {
        return false;
    }
    mpPositions = new mVec3_c[count];
    if (mpPositions == nullptr) {
        return false;
    }
    if (pSize != nullptr) {
        *pSize += count * sizeof(mVec3_c);
    }
    mpRotations = new mAng3_c[count];
    if (mpRotations == nullptr) {
        return false;
    }
    if (pSize != nullptr) {
        *pSize += count * sizeof(mAng3_c);
    }
    mpScales = new mVec3_c[count];
    if (mpScales == nullptr) {
        return false;
    }
    if (pSize != nullptr) {
        *pSize += count * sizeof(mVec3_c);
    }
    for (s32 idx = 0; idx < count; idx++) {
        mpPositions[idx] = mVec3_c::Zero;
        mAng3_c &rot = mpRotations[idx];
        rot.x.set(0);
        rot.y.set(0);
        rot.z.set(0);
        mpScales[idx].set(1.0f, 1.0f, 1.0f);
    }
    return true;
}

void dShpProc2_c::draw() {
    mMtx_c viewMtx;
    getViewMtx(viewMtx);
    mVec3_c *pPositions = mpPositions;
    mAng3_c *pRotations = mpRotations;
    mVec3_c *pScales = mpScales;
    bool *pFlags = mpFlags;
    s32 ctrl = 0;
    dShpProcBase_c::draw(nullptr);
    for (s32 idx = 0; idx < mCount;) {
        if (*pFlags == false) {
            mMtx_c mtx, nrmMtx;
            nrmMtx.transS(*pPositions);
            nrmMtx.ZXYrotM(*pRotations);
            MTXConcat(viewMtx, nrmMtx, nrmMtx);
            mtx.copyFromArray(nrmMtx.arr);
            mtx.scaleM(*pScales);
            nw4r::math::MTX33 mtx3;
            for (int a = 0; a < 3; a++) {
                for (int b = 0; b < 3; b++) {
                    mtx3.m[a][b] = nrmMtx.m[a][b];
                }
            }
            nw4r::g3d::G3DState::SetViewPosNrmMtxArray(mtx, &mtx3, nullptr);
            nw4r::g3d::Draw1Mat1ShpDirectly(nw4r::g3d::ResMat(nullptr), mShp, mtx, nrmMtx, ctrl, nullptr, nullptr);
            if (ctrl == 0) {
                ctrl = 2;
            }
        }
        idx++;
        pPositions++;
        pRotations++;
        pScales++;
        pFlags++;
    }
}

bool dShpProc1_c::create(
    nw4r::g3d::ResMat mat, nw4r::g3d::ResShp shp, s32 count, mHeapAllocator_c *alloc, bool xlu, u32 *pSize
) {
    if (!m3d::proc_c::create(alloc, pSize)) {
        return false;
    }
    if (!init(mat, shp, count, xlu, pSize)) {
        return false;
    }
    mpTransforms = new mMtx_c[count];
    if (mpTransforms == nullptr) {
        return false;
    }
    if (pSize != nullptr) {
        *pSize += count * sizeof(mMtx_c);
    }
    for (s32 idx = 0; idx < count; idx++) {
        MTXIdentity(mpTransforms[idx]);
    }
    return true;
}

void dShpProc1_c::draw() {
    mMtx_c viewMtx;
    getViewMtx(viewMtx);
    s32 ctrl = 0;
    mMtx_c *pTransforms = mpTransforms;
    bool *pFlags = mpFlags;
    dShpProcBase_c::draw(nullptr);
    for (s32 idx = 0; idx < mCount;) {
        if (*pFlags == false) {
            mMtx_c mtx;
            mtx.copyFrom(*pTransforms);
            MTXConcat(viewMtx, mtx, mtx);
            mMtx_c mtx2;
            mtx2.copyFromArray(mtx.arr);
            mtx2.fn_802F1C40(0, 1);
            nw4r::math::MTX33 mtx3;
            for (int a = 0; a < 3; a++) {
                for (int b = 0; b < 3; b++) {
                    mtx3.m[a][b] = mtx2.m[a][b];
                }
            }
            nw4r::g3d::G3DState::SetViewPosNrmMtxArray(mtx, &mtx3, nullptr);
            nw4r::g3d::Draw1Mat1ShpDirectly(nw4r::g3d::ResMat(nullptr), mShp, mtx, mtx2, ctrl, nullptr, nullptr);
            if (ctrl == 0) {
                ctrl = 2;
            }
        }
        idx++;
        pTransforms++;
        pFlags++;
    }
}

void TimeProc::drawXlu() {
    mCallback.enableDraw();
    nw4r::g3d::ScnMdlSimple *pMdl =
        nw4r::g3d::G3dObj::DynamicCast<nw4r::g3d::ScnMdlSimple>(mCallback.mpMdl->getG3dObject());

    // Primero solo profundidad (sin color) y despues el modelo translucido: asi no se ven sus caras internas
    {
        EGG::StateGX::ScopedColor color(false);
        u32 drawMode = nw4r::g3d::RESMDL_DRAWMODE_DEFAULT;
        pMdl->G3dProc(nw4r::g3d::G3dObj::G3DPROC_DRAW_OPA, 0, &drawMode);
    }

    u32 drawMode = nw4r::g3d::RESMDL_DRAWMODE_DEFAULT;
    pMdl->G3dProc(nw4r::g3d::G3dObj::G3DPROC_DRAW_OPA, 0, &drawMode);
    pMdl->G3dProc(nw4r::g3d::G3dObj::G3DPROC_DRAW_XLU, 0, &drawMode);
    mCallback.disableDraw();
}

bool TimeProc::create(m3d::bmdl_c *mdl, int prioXlu, mAllocator_c *alloc) {
    if (!createXlu(prioXlu, alloc)) {
        return false;
    }
    mCallback.mpMdl = mdl;
    setCallback(&mCallback);
    enableCallbackTiming(nw4r::g3d::ScnObj::CALLBACK_TIMING_A);
    enableCallbackTiming(nw4r::g3d::ScnObj::CALLBACK_TIMING_C);
    enableCallbackOp(nw4r::g3d::ScnObj::EXECOP_CALC_VIEW);
    return true;
}

void TimeCallback_c::ExecCallback_CALC_VIEW(
    nw4r::g3d::ScnObj::Timing timing, nw4r::g3d::ScnObj *pObj, u32 param, void *pInfo
) {
    if (timing == nw4r::g3d::ScnObj::CALLBACK_TIMING_A) {
        mMtx_c mtx;
        mpMdl->getWorldMtx(mtx);
        pObj->SetMtx(nw4r::g3d::ScnObj::MTX_WORLD, static_cast<const nw4r::math::MTX34 *>(mtx));
        return;
    }

    if (!field_0x09) {
        s32 start = -109;
        s32 range = 281;
        mMtx_c mtx;
        f32 startZ = start;
        pObj->GetMtx(nw4r::g3d::ScnObj::MTX_VIEW, mtx);
        f32 z = mtx(2, 3);
        if (z < startZ) {
            field_0x08 = 0xFF;
        } else {
            f32 dist = startZ - z;
            f32 max = 1.0f;
            f32 alpha = 1.0f + dist * (range / 10000.0f);
            alpha = cM::minMaxLimit(alpha, 0.0f, max);
            field_0x08 = 255.0f * alpha;
        }
    }

    mpMdl->setTevColorAll(GX_TEVREG1, mColor(0, 0, 0, field_0x08), false);
    if (field_0x08 == 0xFF) {
        enableDraw();
        pObj->SetScnObjOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, true);
    } else {
        disableDraw();
        pObj->SetScnObjOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, false);
    }
}

void TimeCallback_c::enableDraw() {
    mpMdl->setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, false);
    mpMdl->setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, false);
}

void TimeCallback_c::disableDraw() {
    mpMdl->setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);
    mpMdl->setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, true);
}

int MdlWithTimeProc::fn_8001F3B0(nw4r::g3d::ResMdl mdl, mAllocator_c *alloc, u32 bufferOption) {
    if (!m3d::smdl_c::create(mdl, alloc, bufferOption, 1, nullptr)) {
        return false;
    }
    return mProc.create(this, 0x7F, alloc);
}

int MdlWithTimeProc::entry() {
    if (m3d::smdl_c::entry()) {
        return mProc.entry();
    }
    return false;
}

bool AnmMdlWithTimeProc::create(nw4r::g3d::ResMdl mdl, mAllocator_c *alloc, u32 bufferOption) {
    return create(mdl, nullptr, alloc, bufferOption);
}

bool AnmMdlWithTimeProc::create(
    nw4r::g3d::ResMdl mdl, m3d::mdl_c::mdlCallback_c *callback, mAllocator_c *alloc, u32 bufferOption
) {
    if (!m3d::mdl_c::create(mdl, callback, alloc, bufferOption, 1, nullptr)) {
        return false;
    }
    return mProc.create(this, 0x7F, alloc);
}

int AnmMdlWithTimeProc::entry() {
    if (m3d::mdl_c::entry()) {
        return mProc.entry();
    }
    return false;
}

static const char *sLODNames[] = {"%s_M", "%s_L"};

bool dLOD_c::create(const nw4r::g3d::ResFile &file, const char *mdlName, mHeapAllocator_c *alloc, u32 bufferOption) {
    for (s32 i = 0; i < 2; i++) {
        nw4r::g3d::ResMdl mdl = file.GetResMdl(getMdlName(i, mdlName));
        if (mdl.IsValid()) {
            if (!mMdls[i].create(mdl, alloc, bufferOption)) {
                return false;
            }
        }
    }
    return true;
}

const char *dLOD_c::getMdlName(s32 idx, const char *mdlName) {
    static SizedString<32> sName;
    sName.sprintf(sLODNames[idx], mdlName);
    return sName;
}

void dLOD_c::setLODDistance(s32 idx, f32 dist) {
    mMdls[idx].mLODDistance = -dist;
}

m3d::smdl_c *dLOD_c::getMdl(m3d::smdl_c &parent) {
    mMtx_c mtx;
    parent.getLocalMtx(mtx);
    mVec3_c pos;
    mtx.getTranslation(pos);
    nw4r::g3d::Camera camera = m3d::getCamera(0);
    mMtx_c camMtx;
    camera.GetCameraMtx(camMtx);
    mVec3_c viewPos;
    MTXMultVec(camMtx, pos, viewPos);
    for (mdl_c *lod = &mMdls[1]; lod >= &mMdls[0]; lod--) {
        m3d::smdl_c *mdl = lod->mMdl.get();
        if (mdl != nullptr && viewPos.z < lod->mLODDistance) {
            lod->copyFrom(parent);
            return mdl;
        }
    }
    return &parent;
}

bool dLOD_c::mdl_c::create(const nw4r::g3d::ResMdl &mdl, mHeapAllocator_c *alloc, u32 bufferOption) {
    mMdl = new m3d::smdl_c();
    if (!mMdl) {
        return false;
    }
    if (!mMdl->create(mdl, alloc, bufferOption, 1, nullptr)) {
        return false;
    }
    mMdl->calc(false);
    return true;
}

void dLOD_c::mdl_c::copyFrom(m3d::smdl_c &parent) {
    mMtx_c mtx;
    parent.getLocalMtx(mtx);
    mMdl->setLocalMtx(mtx);

    nw4r::g3d::ResMdlInfo info = parent.getResMdl().GetResMdlInfo();
    mMdl->getResMdl();
    nw4r::g3d::ScnMdlSimple *pSrc = nw4r::g3d::G3dObj::DynamicCast<nw4r::g3d::ScnMdlSimple>(parent.getG3dObject());
    nw4r::g3d::ScnMdlSimple *pDst = nw4r::g3d::G3dObj::DynamicCast<nw4r::g3d::ScnMdlSimple>(mMdl->getG3dObject());
    memcpy(pDst->GetWldMtxArray(), pSrc->GetWldMtxArray(), info.GetNumPosNrmMtx() * sizeof(nw4r::math::MTX34));

    nw4r::g3d::ScnLeaf *pSrcLeaf = parent.getG3dObject();
    nw4r::g3d::ScnLeaf *pDstLeaf = mMdl->getG3dObject();
    pDstLeaf->SetPriorityDrawOpa(pSrcLeaf->GetPriorityDrawOpa());
    pDstLeaf->SetPriorityDrawXlu(pSrcLeaf->GetPriorityDrawXlu());
}

bool dMdlLOD_c::create(void *res, const char *mdlName, mHeapAllocator_c *alloc, u32 bufferOption) {
    nw4r::g3d::ResFile file(res);
    if (m3d::smdl_c::create(file.GetResMdl(mdlName), alloc, bufferOption, 1, nullptr)) {
        return mLod.create(file, mdlName, alloc, bufferOption);
    }
    return false;
}

const mColor dLightVolumeMgr_c::sColor(0xC0, 0xC0, 0x60, 0x80);
dLightVolumeMgr_c *dLightVolumeMgr_c::sInstance;

dLightVolumeMgr_c::dLightVolumeMgr_c() {
    sInstance = this;
}

dLightVolumeMgr_c::~dLightVolumeMgr_c() {
    sInstance = nullptr;
}

// Lo que ilumina un farol se suma de amarillo a la escena. Dentro de su volumen está lo que tiene delante una cara de las
// de fuera y detrás una de las de dentro: se cuentan en las marcas de cada píxel.
namespace {

using namespace render::hand;

constexpr native::Look kColor = look({{keep(Raster), keep(Raster)}});
constexpr render::Surface kTras =
    marked(surface(kColor, unseen({FartherOrSame, false}, native::Cull::Front)), render::Marks::Count);
constexpr render::Surface kAnte =
    marked(surface(kColor, unseen({NearerOrSame, false}, native::Cull::Back)), render::Marks::Count);
constexpr render::Surface kQuita =
    marked(surface(kColor, unseen({native::Compare::Always, false}, native::Cull::Back)), render::Marks::Uncount);
constexpr render::Surface kLuz = marked(surface(kColor, pixels(Lighter, NoDepth)), render::Marks::Where);
constexpr render::Surface kLimpia =
    marked(surface(kColor, unseen({native::Compare::Always, false})), render::Marks::Number);

void todo(const render::Surface &con, const GXColor &c) {
    render::PlainVertex *v = render::quads<render::PlainVertex>(&con, render::eye());
    for (u32 i = 0; i < 4; i++) {
        v[i] = {i == 1 || i == 2 ? 1.0f : -1.0f, i < 2 ? 1.0f : -1.0f, -0.5f, {c.r, c.g, c.b, c.a}};
    }
}

} // namespace

void dLightVolumeMgr_c::drawOpa() {
    if (mList.mCount == 0 || !port::dibujo::mira()) {
        return;
    }
    drawVolumes();

    u8 alfa = 0;
    for (VolumeList::Iterator it = mList.GetBeginIter(); it != mList.GetEndIter(); ++it) {
        alfa = it->mVolumeColor.a > alfa ? it->mVolumeColor.a : alfa;
    }
    static const f32 plana[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    port::Ojo ojo;
    port::ojoPlano(ojo, plana);
    if (port::mira(ojo)) {
        const GXColor luz = {sColor.r, sColor.g, sColor.b, alfa};
        todo(kLuz, luz);
        todo(kLimpia, luz);
    }
}

void dLightVolumeMgr_c::add(dLightVolume_c *volume) {
    mList.append(volume);
}

// NONMATCHING - registers of TList::erase
void dLightVolumeMgr_c::reset() {
    mList.clear();
}

void dLightVolumeMgr_c::drawVolumes() {
    for (VolumeList::Iterator it = mList.GetBeginIter(); it != mList.GetEndIter(); ++it) {
        it->setupPass0();
        it->drawShape();
        it->setupPass1();
        it->drawShape();
        it->setupPass2();
        it->drawShape();
    }
}

dLightVolume_c::dLightVolume_c() : mVolumeColor(0) {}

dLightVolume_c::~dLightVolume_c() {}

void dLightVolume_c::setMtx(const mMtx_c &mtx) {
    mMtx.copyFromArray(mtx.arr);
    mInvMtx.copyFromArray(mtx.arr);
    MTXInverse(mInvMtx, mInvMtx);
}

static const render::Surface *sPaso;

void dLightVolumeShp_c::setupPass0() {
    sPaso = &kTras;
}

void dLightVolumeShp_c::setupPass1() {
    sPaso = &kAnte;
}

void dLightVolumeShp_c::setupPass2() {
    sPaso = &kQuita;
}

void dLightVolumeShp_c::drawShape() {
    nw4r::g3d::Camera camera = m3d::getCurrentCamera();
    mMtx_c mtx;
    camera.GetCameraMtx(mtx);
    MTXConcat(mtx, mMtx, mtx);
    port::dibujo::forma(sPaso, mShp, mtx);
}

void dLightVolumeShp_c::create(nw4r::g3d::ResMdl mdl) {
    mMat = mdl.GetResMat(0);
    mShp = mdl.GetResShp(0);
}

bool dLightVolumeSphere_c::isInside(const mVec3_c &pos) {
    mVec3_c localPos;
    MTXMultVec(mInvMtx, pos, localPos);
    return localPos.getSquareMag() <= 1.0f;
}

bool dLightVolumeCone_c::isInside(const mVec3_c &pos) {
    mVec3_c localPos;
    MTXMultVec(mInvMtx, pos, localPos);
    if (localPos.y > 0.0f || localPos.y < -1.0f) {
        return false;
    }
    return 4.0f * (localPos.x * localPos.x + localPos.z * localPos.z) <= localPos.y * localPos.y;
}

bool dBlendAnm1_c::create(nw4r::g3d::ResMdl &mdl, void *anmFile, const char *anmName, mAllocator_c *alloc) {
    mAnmFile = nw4r::g3d::ResFile(anmFile);
    bool ret = mBlend.create(mdl, 2, alloc, nullptr);
    if (!ret) {
        return ret;
    }
    ret = mAnm.create(mdl, &mAnmFile, anmName, alloc);
    if (!ret) {
        return ret;
    }
    for (s32 i = 0; i < 2; i++) {
        mBlend.attach(i, mAnm.getAnm(i), 1.0f);
    }
    return true;
}

void dBlendAnm1_c::play() {
    mAnm.play();
    for (s32 i = 0; i < 2; i++) {
        mBlend.setWeight(i, mAnm.getWeight(i));
    }
}

bool dBlendAnm2_c::create(nw4r::g3d::ResMdl &mdl, void *anmFile, const char *anmName, mAllocator_c *alloc) {
    mAnmFile = nw4r::g3d::ResFile(anmFile);
    bool ret = mBlend.create(mdl, 4, alloc, nullptr);
    if (!ret) {
        return ret;
    }
    for (u32 i = 0; i < 2; i++) {
        ret = getAnm(i).create(mdl, &mAnmFile, anmName, alloc);
        if (!ret) {
            return ret;
        }
    }
    u32 slot = 0;
    for (u32 i = 0; i < 2; i++) {
        for (s32 j = 0; j < 2; j++) {
            mBlend.attach((u16)slot, mAnm[(u16)i].getAnm(j), 1.0f);
            slot++;
        }
    }
    return true;
}

void dBlendAnm2_c::play() {
    s32 slot = 0;
    for (u32 i = 0; i < 2; i++) {
        getAnm(i).play();
        for (s32 j = 0; j < 2; j++) {
            mBlend.setWeight(slot, mAnm[(u16)i].getWeight(j));
            slot++;
        }
    }
}

void dBlendAnm2_c::remove() {
    for (u32 i = 0; i < 2; i++) {
        getAnm(i).remove();
    }
}

bool dCrossfadeAnm_c::create(
    nw4r::g3d::ResMdl &mdl, nw4r::g3d::ResFile *pFile, const char *anmName, mAllocator_c *alloc
) {
    mpFile = pFile;
    nw4r::g3d::ResAnmChr anm = mpFile->GetResAnmChr(anmName);
    mAnmIdx = -1;
    for (s32 i = 0; i < 2; i++) {
        mWeights[i] = 1.0f;
        bool ret = mAnm[i].create2(mdl, anm, alloc);
        if (!ret) {
            return ret;
        }
    }
    return true;
}

bool dCrossfadeAnm_c::setAnm(
    m3d::bmdl_c &mdl, const char *anmName, s32 idx, bool skipSame, m3d::playMode_e mode, f32 blendFrames
) {
    f32 rate = 1.0f / blendFrames;
    if (skipSame && mAnmIdx == idx) {
        return false;
    }
    if (mAnmIdx == -1 || rate == 1.0f) {
        mBlend = 1.0f;
        mWeights[0] = 1.0f;
        mWeights[1] = 0.0f;
        mAnmIdx = idx;
        mAnm[0].setAnm(mdl, mpFile->GetResAnmChr(anmName), mode);
        mCurrent = 0;
    }
    if (mBlend >= 0.5f && mBlend < 1.0f) {
        if (mCurrent == 0) {
            mCurrent = 1;
        } else {
            mCurrent = 0;
        }
    }
    mBlend = 0.0f;
    mAnmIdx = idx;
    if (mCurrent == 0) {
        mAnm[1].setAnm(mdl, mpFile->GetResAnmChr(anmName), mode);
        mWeights[0] = 1.0f;
        mWeights[1] = 0.0f;
    } else {
        mAnm[0].setAnm(mdl, mpFile->GetResAnmChr(anmName), mode);
        mWeights[0] = 0.0f;
        mWeights[1] = 1.0f;
    }
    mBlendRate = rate;
    return true;
}

void dCrossfadeAnm_c::play() {
    if (!(mBlend >= 1.0f)) {
        calcBlend();
    }
    for (u32 i = 0; i < 2; i++) {
        getAnm(i)->play();
    }
}

void dCrossfadeAnm_c::setRate(f32 rate) {
    for (u32 i = 0; i < 2; i++) {
        getAnm(i)->setRate(rate);
    }
}

void dCrossfadeAnm_c::remove() {
    for (u32 i = 0; i < 2; i++) {
        getAnm(i)->remove();
    }
}

void dCrossfadeAnm_c::calcBlend() {
    mBlend += mBlendRate;
    if (mBlend >= 1.0f) {
        mBlend = 1.0f;
        if (mCurrent == 0) {
            mCurrent = 1;
            mWeights[0] = 0.0f;
            mWeights[1] = 1.0f;
        } else {
            mCurrent = 0;
            mWeights[0] = 1.0f;
            mWeights[1] = 0.0f;
        }
    } else if (mCurrent == 0) {
        mWeights[1] = mBlend;
        mWeights[0] = 1.0f - mBlend;
    } else {
        mWeights[0] = mBlend;
        mWeights[1] = 1.0f - mBlend;
    }
}

bool dCrossfadeAnm_c::bind(nw4r::g3d::ResMdl mdl, u32 target, nw4r::g3d::AnmObjChr::BindOption option) {
    for (s32 i = 0; i < 2; i++) {
        nw4r::g3d::AnmObjChr *pObj = static_cast<nw4r::g3d::AnmObjChr *>(mAnm[i].getAnimObj());
        bool ret = pObj->Bind(mdl, target, option);
        if (!ret) {
            return ret;
        }
    }
    return true;
}

void dCrossfadeAnm_c::release() {
    for (s32 i = 0; i < 2; i++) {
        mAnm[i].getAnimObj()->Release();
    }
}

bool dBlendMdlBase_c::create(
    void *mdlFile, void *anmFile, const char *mdlName, const char *anmName, mAllocator_c *alloc, u32 bufferOption,
    int nView, u32 *pSize
) {
    mMdlFile = nw4r::g3d::ResFile(mdlFile);
    nw4r::g3d::ResMdl mdl(nullptr);
    mdl = mMdlFile.GetResMdl(mdlName);
    bool ret = m3d::mdl_c::create(mdl, alloc, bufferOption, nView, pSize);
    if (!ret) {
        return ret;
    }
    ret = getAnm()->create(mdl, anmFile, anmName, alloc);
    if (!ret) {
        return ret;
    }
    m3d::mdl_c::setAnm(getAnm()->mBlend);
    return true;
}

bool dBlendMdlBase_c::setAnmInternal(
    const char *anmName, s32 idx, s32 mode, bool skipSame, m3d::playMode_e playMode, f32 blendFrames
) {
    if (idx < 0) {
        skipSame = false;
    }
    bool ret = false;
    if (mode == 0) {
        if (getAnm()->getAnm()->setAnm(*this, anmName, idx, skipSame, playMode, blendFrames)) {
            ret = m3d::mdl_c::setAnm(getAnm()->mBlend, 1.0f);
        }
    } else if (mode == 2) {
        if (getAnm()->getAnm()->setAnm(*this, anmName, idx, skipSame, playMode, blendFrames)) {
            ret = m3d::mdl_c::setAnm(getAnm()->mBlend, blendFrames);
        }
    } else {
        if (getAnm()->getAnm()->setAnm(*this, anmName, idx, playMode != 0, m3d::PLAY_MODE_4, 1.0f)) {
            ret = m3d::mdl_c::setAnm(getAnm()->mBlend, blendFrames);
        }
    }
    return ret;
}

bool dBlendMdlBase_c::setAnimation(
    const char *anmName, s32 idx, s32 mode, bool skipSame, m3d::playMode_e playMode, f32 blendFrames
) {
    if (idx < 0) {
        skipSame = false;
    }
    bool ret = setAnmInternal(anmName, idx, mode, skipSame, playMode, blendFrames);
    if (!ret) {
        return ret;
    }
    return loadSounds(anmName);
}

bool dBlendMdlBase_c::create(
    dAcBase_c &ac, void *mdlFile, void *anmFile, const char *mdlName, const char *anmName, mAllocator_c *alloc,
    u32 bufferOption, int nView, u32 *pSize
) {
    bool ret = create(mdlFile, anmFile, mdlName, anmName, alloc, bufferOption, nView, pSize);
    if (!ret) {
        return ret;
    }
    mpSoundSource = ac.getSoundSource();
    return true;
}

// Dropped by the linker in the game, so its real body is not known (see the comment in the class)
void dFileMdl_c::remove() {
    m3d::mdl_c::remove();
}

dBlendMdlBase_c::~dBlendMdlBase_c() {
    if (mpSoundSource != nullptr && mpSoundSource->hasPlayingSounds()) {
        do {
            VIWaitForRetrace();
        } while (mpSoundSource->hasPlayingSounds());
    }
}

bool dBlendMdlBase_c::loadSounds(const char *anmName) {
    if (mpSoundSource == nullptr || !mpSoundSource->hasAnimSound()) {
        return true;
    }

    SizedString<64> resPath;
    resPath.sprintf("%s.brasd", anmName);
    mpSoundData = getAnm()->getFile().GetExternalData(resPath);
    if (mpSoundData == nullptr) {
        mpSoundData = getMdlFile().GetExternalData(resPath);
    }
    mpSoundSource->load(mpSoundData, anmName);
    syncSoundFrame();
    return true;
}

bool dBlendMdl2_c::bindPart(
    const char *mdlName, s32 part, u32 target, nw4r::g3d::AnmObjChr::BindOption option
) {
    return mAnm.getPart(part).bind(mMdlFile.GetResMdl(mdlName), target, option);
}

void dBlendMdl2_c::releasePart(s32 part) {
    mAnm.getPart(part).release();
}

bool dBlendMdl2_c::setAnimation(
    const char *anmName, s32 idx, s32 mode, bool skipSame, m3d::playMode_e playMode, f32 blendFrames
) {
    if (idx < 0) {
        skipSame = false;
    }
    bool ret = false;
    if (mode == 0) {
        bool set0 = setAnm0(anmName, idx, mode, skipSame, playMode, blendFrames);
        bool set1 = setAnm1(anmName, idx, mode, skipSame, playMode, blendFrames);
        if (set0 || set1) {
            ret = m3d::mdl_c::setAnm(getAnm()->mBlend, 1.0f);
        }
    } else {
        bool set0 = setAnm0(anmName, idx, mode, skipSame, playMode, blendFrames);
        bool set1 = setAnm1(anmName, idx, mode, skipSame, playMode, blendFrames);
        if (set0 || set1) {
            ret = m3d::mdl_c::setAnm(getAnm()->mBlend, blendFrames);
        }
    }
    return ret;
}

bool dBlendMdl2_c::setAnms(
    const char *anmName0, s32 idx0, const char *anmName1, s32 idx1, s32 mode, bool skipSame, m3d::playMode_e playMode,
    f32 blendFrames
) {
    bool ret = false;
    if (mode == 0) {
        bool set0 = setAnm0(anmName0, idx0, mode, skipSame, playMode, blendFrames);
        // idx0 is also what the game passes here
        bool set1 = setAnm1(anmName1, idx0, mode, skipSame, playMode, blendFrames);
        if (set0 || set1) {
            ret = m3d::mdl_c::setAnm(getAnm()->mBlend, 1.0f);
        }
    } else {
        bool set0 = setAnm0(anmName0, idx0, mode, skipSame, playMode, blendFrames);
        bool set1 = setAnm1(anmName1, idx1, mode, skipSame, playMode, blendFrames);
        if (set0 || set1) {
            ret = m3d::mdl_c::setAnm(getAnm()->mBlend, blendFrames);
        }
    }
    if (ret) {
        loadSounds(anmName0);
    }
    return ret;
}

bool dBlendMdl2_c::setAnm0(
    const char *anmName, s32 idx, s32 mode, bool skipSame, m3d::playMode_e playMode, f32 blendFrames
) {
    if (idx < 0) {
        skipSame = false;
    }
    bool ret;
    if (mode == 0) {
        ret = mAnm.getPart(0).setAnm(*this, anmName, idx, skipSame, playMode, blendFrames);
    } else {
        ret = mAnm.getPart(0).setAnm(*this, anmName, idx, playMode != 0, m3d::PLAY_MODE_4, 1.0f);
    }
    if (ret) {
        bindAnm0(idx);
        loadSounds(anmName);
    }
    return ret;
}

bool dBlendMdl2_c::setAnm1(
    const char *anmName, s32 idx, s32 mode, bool skipSame, m3d::playMode_e playMode, f32 blendFrames
) {
    if (idx < 0) {
        skipSame = false;
    }
    bool ret;
    if (mode == 0) {
        ret = mAnm.getPart(1).setAnm(*this, anmName, idx, skipSame, playMode, blendFrames);
    } else {
        ret = mAnm.getPart(1).setAnm(*this, anmName, idx, playMode != 0, m3d::PLAY_MODE_4, 1.0f);
    }
    bindAnm1(idx);
    return ret;
}

void dBlendMdlBase_c::applyBlend(s32 mode, f32 blendFrames) {
    if (mode == 0) {
        m3d::mdl_c::setAnm(getAnm()->mBlend, 1.0f);
    } else {
        m3d::mdl_c::setAnm(getAnm()->mBlend, blendFrames);
    }
}
