#include "toBeSorted/d_d3d.h"

#include "common.h"
#include "d/a/obj/d_a_obj_base.h"
#include "d/d_gfx.h"
#include "d/d_light_env.h"
#include "d/d_sc_game.h"
#include "d/d_stage_mgr.h"
#include "d/d_sys.h"
#include "d/d_zev.h"
#include "d/t/d_t_siren.h"
#include "egg/gfx/eggCpuTexture.h"
#include "egg/gfx/eggDrawGX.h"
#include "egg/gfx/eggG3DUtility.h"
#include "egg/gfx/eggGlobalDrawState.h"
#include "egg/gfx/eggLightManager.h"
#include "egg/gfx/eggLightTexture.h"
#include "egg/gfx/eggLightTextureMgr.h"
#include "egg/gfx/eggScreen.h"
#include "egg/gfx/eggStateGX.h"
#include "egg/gfx/eggTextureBuffer.h"
#include "m/m3d/m3d.h"
#include "m/m3d/m_anmmdl.h"
#include "m/m3d/m_proc.h"
#include "m/m3d/m_scnleaf.h"
#include "m/m_color.h"
#include "m/m_heap.h"
#include "m/m_video.h"
#include "nw4r/g3d/g3d_scnmdl.h"
#include "nw4r/g3d/g3d_scnobj.h"
#include "nw4r/g3d/res/g3d_resanmchr.h"
#include "nw4r/g3d/res/g3d_resfile.h"
#include "nw4r/g3d/res/g3d_resmat.h"
#include "nw4r/g3d/res/g3d_resmdl.h"
#include "nw4r/g3d/res/g3d_restev.h"
#include "port/efecto.hpp"
#include "port/imagen.hpp"
#include "port/ojo.hpp"
#include "render/hand.hpp"
#include "render/render.hpp"
#include "rvl/GX/GXTexture.h"
#include "rvl/GX.h"
#include "rvl/VI/vi.h"
#include "s/s_Math.h"
#include "sized_string.h"

#include <cstring>

extern "C" void swNativo(void);
extern "C" void *linearMemAlign(size_t, size_t);
extern "C" void linearFree(void *);
#include "toBeSorted/arc_managers/oarc_manager.h"

namespace d3d {

static EGG::Screen sSomeScreen;
static SomeList l_list;

struct LightTextureDef {
    const char *mName;
    u8 mIndex;
    u8 mByte2;
    u8 mFlag;
};

static const LightTextureDef sLightTextures[] = {
    {  "LmChaMulti", 0x00, 0x0A, 0x01},
    {   "LmChaSkin", 0x00, 0x0B, 0x01},
    {    "LmChaAdd", 0x02, 0x0C, 0x00},
    {   "LmBGMulti", 0x03, 0x00, 0x01},
    {     "LmBGAdd", 0x04, 0x00, 0x00},
    { "LmBGMulti00", 0x05, 0x00, 0x01},
    { "LmBGMulti01", 0x06, 0x00, 0x01},
    { "LmBGMulti02", 0x07, 0x00, 0x01},
    {   "LmGetItem", 0x0A, 0x00, 0x01},
    {"LmGetItemAdd", 0x0B, 0x00, 0x01},
};

struct GradientTextureDef {
    const char *mPath;
    u8 mIndex;
};

static const GradientTextureDef GRADIENT_LIGHT_TEXTURE_DEFS[] = {
    {"tex/GraChaMulti.bti", 0x0A},
    { "tex/GraChaSkin.bti", 0x0B},
    { "tex/GraChaAdd0.bti", 0x0C},
    { "tex/GraChaAdd1.bti", 0x0D},
    { "tex/GraUIMulti.bti", 0x0E},
    {  "tex/GraUIAdd0.bti", 0x0F},
    {  "tex/GraUIAdd1.bti", 0x10},
    { "tex/GraGetItem.bti", 0x11},
};

// PORT: GX - crea las texturas de luz (lightmaps) que tinen personajes y escenario; se redibujan cada fotograma
// NONMATCHING - registros en la escritura de mpByteData2
bool create(EGG::Heap *pHeap) {
    EGG::LightTexture::setUseDebug(true);
    bool ok = m3d::create(pHeap, GX_PF_RGBA6_Z24, dSys_c::getClearColor(), 0x200, 0x200, 0x80, 0x80, 1, 1);
    if (!ok) {
        return false;
    }
    EGG::StateGX::setTMemLayout(7);
    m3d::createLightMgr(pHeap, 0x80, 8, 3, true, 0);
    EGG::LightTextureManager *mgr = m3d::getLightMgr(0)->GetTextureMgr();
    for (u32 i = 0; i < ARRAY_LENGTH(sLightTextures); i++) {
        u16 idx;
        {
            mHeap heap(pHeap);
            idx = mgr->createTexture(sLightTextures[i].mName);
        }
        EGG::LightTexture *tex = mgr->getTexture(idx);
        tex->onByte1(0);
        tex->setByte2(sLightTextures[i].mIndex, sLightTextures[i].mByte2);
        tex->setField0x36Flag(sLightTextures[i].mFlag);
    }
    EGG::G3DUtility::create(0x8000, pHeap);
    m3d::getScnRoot();
    return true;
}

void fn_80016860() {
    m3d::reset();
    EGG::StateGX::GXSetAlphaUpdate_(false);
}

void createLightTextures() {
    EGG::LightManager *mgr = m3d::getLightMgr(0);
    for (u32 i = 0; i < ARRAY_LENGTH(GRADIENT_LIGHT_TEXTURE_DEFS); i++) {
        EGG::LightTexture::loadTextureFromResTimg(
            GRADIENT_LIGHT_TEXTURE_DEFS[i].mIndex,
            static_cast<EGG::ResTIMG *>(
                OarcManager::GetInstance()->getData("System", GRADIENT_LIGHT_TEXTURE_DEFS[i].mPath)
            )
        );
    }
    const void *data = OarcManager::GetInstance()->getData("System", "dat/default.blmap");
    mgr->GetTextureMgr()->createTexturesFromBin(data);
}

void fn_80016930() {
    m3d::drawLightMapTexture(0);
    EGG::StateGX::GXSetAlphaUpdate_(false);
}

void worldToScreen(mVec3_c &result, const mVec3_c &worldPos) {
    nw4r::g3d::Camera cam = dStageMgr_c::GetInstance()->getCamera(0);
    f32 y, height, near, far;
    cam.GetViewport(nullptr, &y, nullptr, &height, &near, &far);
    cam.Project(&result, worldPos);
    result.x = cM::minMaxLimit(result.x, -999999.9f, 999999.9f);
    result.y = cM::minMaxLimit(result.y, -999999.9f, 999999.9f);
    result.z = cM::minMaxLimit(result.z, -999999.9f, 999999.9f);
    result.x -= dGfx_c::getWidth4x3LimitF();
    result.y = dGfx_c::getCurrentScreenHeightLimitF() -
               (result.y - y) / height * dGfx_c::getCurrentScreenHeightF();
}

bool isOnScreen(const mVec3_c &worldPos) {
    mVec3_c pos;
    nw4r::g3d::Camera cam = dStageMgr_c::GetInstance()->getCamera(0);
    f32 x, y, width, height, near, far;
    cam.GetViewport(&x, &y, &width, &height, &near, &far);
    cam.Project(&pos, worldPos);
    return 0.0f <= pos.x && pos.x < width && 0.0f <= pos.y && pos.y < height && near <= pos.z && pos.z < far;
}

void screenToWorld(mVec3_c &result, const mVec3_c &screenPos) {
    nw4r::math::MTX44 projMtx;
    mMtx_c mtx;
    nw4r::g3d::Camera cam = dStageMgr_c::GetInstance()->getCamera(0);
    cam.GetProjectionMtx(&projMtx);
    mVec3_c viewPos(
        screenPos.x * screenPos.z / projMtx._00, screenPos.y * -screenPos.z / projMtx._11, -screenPos.z
    );
    cam.GetCameraMtx(mtx);
    MTXInverse(mtx, mtx);
    MTXMultVec(mtx, viewPos, result);
}

AnmMdlWrapper::AnmMdlWrapper() : mpSoundSource(nullptr), mpSoundData(nullptr) {}

AnmMdlWrapper::~AnmMdlWrapper() {
    if (mpSoundSource != nullptr) {
        if (mpSoundSource->hasPlayingSounds()) {
            do {
                VIWaitForRetrace();
            } while (mpSoundSource->hasPlayingSounds());
        }
    }
}

bool AnmMdlWrapper::create(
    dAcBase_c &ac, void *mdlFile, void *anmFile, const char *mdlName, const char *anmName, u32 bufferOption
) {
    if (!m3d::mdlAnmChr::create(mdlFile, anmFile, mdlName, anmName, &ac.mAllocator, bufferOption, 1, nullptr)) {
        return false;
    }
    mpSoundSource = ac.getSoundSource();
    return true;
}

bool AnmMdlWrapper::create2(
    dAcBase_c &ac, void *mdlFile, void *anmFile, const char *mdlName, const char *anmName, u32 bufferOption
) {
    return create(ac, mdlFile, anmFile, mdlName, anmName, bufferOption);
}

bool AnmMdlWrapper::create(
    dAcBase_c &ac, void *mdlFile, void *anmFile, const char *mdlName, const char *anmName,
    m3d::mdl_c::mdlCallback_c *callback, u32 bufferOption
) {
    if (!m3d::mdlAnmChr::create(
            mdlFile, anmFile, mdlName, anmName, callback, &ac.mAllocator, bufferOption, 1, nullptr
        )) {
        return false;
    }
    mpSoundSource = ac.getSoundSource();
    return true;
}

bool AnmMdlWrapper::create2(
    dAcBase_c &ac, void *mdlFile, void *anmFile, const char *mdlName, const char *anmName,
    m3d::mdl_c::mdlCallback_c *callback, u32 bufferOption
) {
    return create(ac, mdlFile, anmFile, mdlName, anmName, callback, bufferOption);
}

bool AnmMdlWrapper::create(dAcBase_c &ac, void *resFile, const char *mdlName, const char *anmName, u32 bufferOption) {
    return create(ac, resFile, resFile, mdlName, anmName, bufferOption);
}

bool AnmMdlWrapper::create2(dAcBase_c &ac, void *resFile, const char *mdlName, const char *anmName, u32 bufferOption) {
    return create(ac, resFile, mdlName, anmName, bufferOption);
}

bool AnmMdlWrapper::create(
    dAcBase_c &ac, void *mdlFile, const char *mdlName, const char *anmName, m3d::mdl_c::mdlCallback_c *callback,
    u32 bufferOption
) {
    return create(ac, mdlFile, mdlFile, mdlName, anmName, callback, bufferOption);
}

bool AnmMdlWrapper::create2(
    dAcBase_c &ac, void *mdlFile, const char *mdlName, const char *anmName, m3d::mdl_c::mdlCallback_c *callback,
    u32 bufferOption
) {
    return create(ac, mdlFile, mdlName, anmName, callback, bufferOption);
}

void AnmMdlWrapper::play() {
    m3d::mdlAnmChr::play();
    syncAnmFrame();
}

void AnmMdlWrapper::setFrame(f32 frame) {
    m3d::mdlAnmChr::setFrame(frame);
    syncAnmFrame();
}

bool AnmMdlWrapper::setAnm(const char *name, m3d::playMode_e mode, f32 frame) {
    if (!m3d::mdlAnmChr::setAnm(name, mode, frame)) {
        return false;
    }
    return loadSounds(name);
}

void AnmMdlWrapper::setRate(f32 rate) {
    m3d::mdlAnmChr::setRate(rate);
    setSoundRate(rate);
}

void AnmMdlWrapper::setSoundSource(dSoundSourceIf_c *pSource) {
    mpSoundSource = pSource;
}

bool AnmMdlWrapper::loadSounds(const char *name) {
    if (mpSoundSource == nullptr || !mpSoundSource->hasAnimSound()) {
        return true;
    }

    SizedString<64> resPath;
    resPath.sprintf("%s.brasd", name);
    mpSoundData = mAnmFile.GetExternalData(resPath);
    if (mpSoundData == nullptr) {
        mpSoundData = mMdlFile.GetExternalData(resPath);
    }
    mpSoundSource->load(mpSoundData, name);

    return true;
}

void AnmMdlWrapper::setSoundRate(f32 rate) {
    if (mpSoundSource != nullptr) {
        mpSoundSource->setRate(rate);
    }
}

void AnmMdlWrapper::syncAnmFrame() {
    if (mpSoundSource != nullptr) {
        mpSoundSource->setFrame(getAnm().getFrame());
    }
}

bool AnmMdlWrapper2::createExt(
    dAcBase_c &ac, void *mdlFile, void *anmFile, void *ext1, void *ext2, const char *mdlName, const char *anmName,
    m3d::mdl_c::mdlCallback_c *callback, u32 bufferOption
) {
    if (!create2(ac, mdlFile, anmFile, mdlName, anmName, callback, bufferOption)) {
        return false;
    }

    if (ext1 != nullptr) {
        mExt1 = nw4r::g3d::ResFile(ext1);
        mHasExt1 = true;
    }

    if (ext2 != nullptr) {
        mExt2 = nw4r::g3d::ResFile(ext2);
        mHasExt2 = true;
    }

    if (mHasExt1) {
        mExt1.Bind(mMdlFile);
    }

    if (mHasExt2) {
        mExt2.Bind(mMdlFile);
    }

    return true;
}

bool AnmMdlWrapper::create3(
    dAcBase_c &ac, void *mdlFile, void *anmFile, const char *mdlName, const char *anmName,
    m3d::mdl_c::mdlCallback_c *callback, u32 bufferOption
) {
    return create2(ac, mdlFile, anmFile, mdlName, anmName, callback, bufferOption);
}

bool AnmMdlWrapper2::setAnm(const char *anmFile, m3d::playMode_e mode, f32 frame) {
    nw4r::g3d::ResAnmChr res = mAnmFile.GetResAnmChr(anmFile);
    if (!res.IsValid()) {
        if (mHasExt1) {
            res = mExt1.GetResAnmChr(anmFile);
            if (!res.IsValid()) {
                if (mHasExt2) {
                    res = mExt2.GetResAnmChr(anmFile);
                    if (!res.IsValid()) {
                        res = mMdlFile.GetResAnmChr(anmFile);
                    }
                }
            }
        }
    }

    mAnm.setAnm(mMdl, res, mode);
    if (mMdl.setAnm(mAnm, frame)) {
        return loadSounds(anmFile);
    }
    return false;
}

void insertNode(SomeListNode *node, f32 a, f32 b) {
    node->field_0x04 =
        ((a * dGfx_c::getCurrentScreenTo4x3WidthScaleF()) - 0.5f) + dGfx_c::getCurrentScreenWidthLimitF();
    node->field_0x06 = (dGfx_c::getCurrentScreenHeightLimitF() - 0.5f) - b;
    l_list.append(node);
}

// NONMATCHING - el original no comparte la direccion del nodo final de TList entre GetBeginIter y GetEndIter
void clearList() {
    l_list.clear();
}

// Lo hondo que está la imagen en cada punto apuntado (destellos del sol, marcas sobre la gente). La PICA contesta dos o tres
// pasos después: hasta entonces vale lo último que se supo de ese punto.
void fn_80017500() {
    struct Pregunta {
        const SomeListNode *de;
        unsigned cual;
    };
    static Pregunta sPreguntas[4][render::kMostDepths];
    static u32 sCuantas[4], sVez;
    if (l_list.mCount == 0) {
        return;
    }

    const u32 esta = ++sVez % 4;
    sCuantas[esta] = 0;
    const EGG::Screen::DataEfb &efb = sSomeScreen.GetDataEfb();
    u16 x1 = efb.vp.x1;
    u16 y1 = efb.vp.y1;
    u16 x2 = efb.vp.x2;
    u16 y2 = efb.vp.y2;
    u16 height = sSomeScreen.GetSize().y;
    f32 scale = height / dGfx_c::getCurrentScreenHeightF();
    for (SomeList::Iterator it = l_list.GetBeginIter(); it != l_list.GetEndIter(); ++it) {
        f32 efbX, efbY;
        sSomeScreen.ConvertToEfb(it->field_0x04, scale * it->field_0x06, &efbX, &efbY);
        u16 x = efbX;
        u16 y = efbY;
        if (x < x1 || x >= x2 || y < y1 || y >= y2) {
            it->field_0x08 = 0x00FFFFFF;
            continue;
        }
        bool sabido = false;
        for (u32 hace = 1; hace < 4 && !sabido; ++hace) {
            const u32 vez = (sVez - hace) % 4;
            for (u32 i = 0; i < sCuantas[vez] && !sabido; ++i) {
                u32 hondo;
                if (sPreguntas[vez][i].de == &*it && render::depthAnswer(sPreguntas[vez][i].cual, hondo)) {
                    it->field_0x08 = hondo;
                    sabido = true;
                }
            }
        }
        if (sCuantas[esta] < render::kMostDepths) {
            sPreguntas[esta][sCuantas[esta]++] = {&*it, render::askDepth(efbX * (400.0f / 608), efbY * (240.0f / 456))};
        }
    }
}

void fn_800176E0(const EGG::Screen &screen) {
    sSomeScreen.CopyFromAnother(screen);
}

// PORT: GX - escribe los colores TEV de los materiales especiales "MA0x" segun la paleta de la zona
void unk2(nw4r::g3d::ResMat &mat, nw4r::g3d::ResMatTevColor &clr, ActorLighting *info) {
    dLightEnv_c &pllt = dLightEnv_c::GetInstance();
    const char *name = mat.GetName();
    if (name != nullptr && name[0] == 'M' && name[1] == 'A' && name[2] == '0') {
        char idx = name[3];
        if (idx == '0') {
            if (clr.IsValid()) {
                clr.GXSetTevKColor(GX_KCOLOR3, pllt.GetCurrentDefaultMcf().MA00_kColor3);
                clr.DCStore(false);
                if (info != nullptr) {
                    info->mTevK3Color = pllt.GetCurrentDefaultMcf().MA00_kColor3;
                    info->mUseTevK3 = true;
                }
            }
        } else if (idx == '1') {
            if (clr.IsValid()) {
                clr.GXSetTevColor(GX_TEVREG1, pllt.GetCurrentDefaultMcf().MA01_tevReg1);
                clr.GXSetTevKColor(GX_KCOLOR2, pllt.GetCurrentDefaultMcf().MA01_kColor2);
                clr.DCStore(false);
                if (info != nullptr) {
                    info->mTev1Color = pllt.GetCurrentDefaultMcf().MA01_tevReg1;
                    info->mUseTev1 = true;
                    info->mTevK2Color = pllt.GetCurrentDefaultMcf().MA01_kColor2;
                    info->mUseTevK2 = true;
                }
            }
        } else if (idx == '2') {
            if (clr.IsValid()) {
                clr.GXSetTevColor(GX_TEVREG1, pllt.GetCurrentDefaultMcf().MA02_tevReg1);
                clr.GXSetTevKColor(GX_KCOLOR2, pllt.GetCurrentDefaultMcf().MA02_kColor2);
                clr.DCStore(false);
                if (info != nullptr) {
                    info->mTev1Color = pllt.GetCurrentDefaultMcf().MA02_tevReg1;
                    info->mUseTev1 = true;
                    info->mTevK2Color = pllt.GetCurrentDefaultMcf().MA02_kColor2;
                    info->mUseTevK2 = true;
                }
            }
        } else if (idx == '3') {
            if (clr.IsValid()) {
                clr.GXSetTevKColor(GX_KCOLOR3, pllt.GetCurrentDefaultMcf().MA03_kColor3);
                clr.DCStore(false);
                if (info != nullptr) {
                    info->mTevK3Color = pllt.GetCurrentDefaultMcf().MA03_kColor3;
                    info->mUseTevK3 = true;
                }
            }
        } else if (idx == '5') {
            if (clr.IsValid()) {
                clr.GXSetTevColor(GX_TEVREG1, ActorLighting::getLightTev1Color());
                clr.GXSetTevColor(GX_TEVREG2, ActorLighting::getLightTev2Color());
                clr.GXSetTevKColor(GX_KCOLOR3, pllt.GetCurrentSpf().field_0x1A4.field_0x00.field_0x00);
                clr.DCStore(false);
                if (info != nullptr) {
                    info->mTev1Color = ActorLighting::getLightTev1Color();
                    info->mUseTev1 = true;
                    info->mTev2Color = ActorLighting::getLightTev2Color();
                    info->mUseTev2 = true;
                    info->mTevK3Color = pllt.GetCurrentSpf().field_0x1A4.field_0x00.field_0x00;
                    info->mUseTevK3 = true;
                }
            }
        } else if (idx == '6') {
            if (clr.IsValid()) {
                clr.GXSetTevKColor(GX_KCOLOR3, pllt.GetCurrentDefaultMcf().MA06_kColor3);
                clr.DCStore(false);
                if (info != nullptr) {
                    info->mTevK3Color = pllt.GetCurrentDefaultMcf().MA06_kColor3;
                    info->mUseTevK3 = true;
                }
            }
        }
    }
}

void setRoomTevColors(const nw4r::g3d::ResMdl &mdl, int b1, bool bUnk) {
    dLightEnv_c &pllt = dLightEnv_c::GetInstance();

    for (u32 i = 0; i < mdl.GetResMatNumEntries(); i++) {
        nw4r::g3d::ResMat mat = mdl.GetResMat(i);
        nw4r::g3d::ResMatMisc misc = mat.GetResMatMisc();
        nw4r::g3d::ResMatTevColor clr = mat.GetResMatTevColor();

        unk2(mat, clr, nullptr);

        nw4r::g3d::ResMat mat2 = mdl.GetResMat(i);
        nw4r::g3d::ResTev tev = mat2.GetResTev();
        // Apply false colors in trials
        if (tev.IsValid() && dScGame_c::currentSpawnInfo.getTrial() == SpawnInfo::TRIAL) {
            if (pllt.get0x2DE8() == 0) {
                if (!dTgSiren_c::isOutOfTime()) {
                    // blue -> green
                    tev.GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_GREEN, GX_CH_ALPHA);
                    tev.DCStore(false);
                } else {
                    // red -> green, blue -> red
                    tev.GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_GREEN, GX_CH_GREEN, GX_CH_RED, GX_CH_ALPHA);
                    tev.DCStore(false);
                }
            } else {
                // no change
                tev.GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_ALPHA);
                tev.DCStore(false);
            }
        }

        if (b1 == 1) {
            misc.SetLightSetIdx(b1);
        }
        nw4r::g3d::ResMatChan chan = mat.GetResMatChan();
        chan.GXSetChanAmbColor(GX_COLOR0, mColor(0xFF, 0xFF, 0xFF, 0xFF));
    }
}

static f32 fn_80017CF0(ActorLighting *info) {
    f32 value = info->field_0x38;
    if (dScGame_c::isCurrentStage("F103")) {
        value = 0.0f;
    } else if (999999.0f == value || info->mLightingCode == 0x1F || info->mLightingCode == 0x10) {
        if (info->mLightingCode == 0 || info->mLightingCode == 0x10) {
            value = 1.0f;
        } else if (info->mLightingCode == 1) {
            value = -1.0f;
        } else if (info->mLightingCode == 0xE) {
            value = -1.0f;
        } else {
            value = 0.0f;
        }
    } else if (info->mLightingCode == 0) {
        if (value < 0.0f) {
            value = 1.8f;
        }
        sLib::addCalc(&value, 1.0f, 0.05f, 0.025f, 0.005f);
    } else if (info->mLightingCode == 1) {
        if (value > 0.0f) {
            value = -0.4f;
        }
        sLib::addCalc(&value, -1.0f, 0.05f, 0.025f, 0.005f);
    } else if (info->mLightingCode == 0xE) {
        if (EventManager::isInEvent() && EventManager::isCurrentEvent("STB")) {
            if (value > 0.0) {
                value = -0.08f;
            }
            sLib::addCalc(&value, -1.0f, 0.0025f, 0.025f, 0.00001f);
        } else {
            if (value > 0.0) {
                value = -0.39f;
            }
            sLib::addCalc(&value, -1.0f, 0.005f, 0.05f, 0.005f);
        }
    } else {
        sLib::addCalc(&value, 0.0f, 0.05f, 0.025f, 0.005f);
    }

    info->field_0x38 = value;
    return value;
}

// PORT: GX - intercambia canales con la tabla swap del TEV: tinte verde/rojo de las pruebas del Reino Silencioso
static void fn_80017F20(
    ActorLighting *info, nw4r::g3d::ResMatMisc &misc, nw4r::g3d::ResTev &copiedTev, nw4r::g3d::ResTev &tev
) {
    dLightEnv_c &pllt = dLightEnv_c::GetInstance();
    SpawnInfo &spawn = dScGame_c::currentSpawnInfo;

    u8 type = info->field_0x61;
    bool applyFilter = spawn.getTrial() == SpawnInfo::TRIAL && type != 2 && type != 3;
    if (applyFilter) {
        if (copiedTev.IsValid()) {
            if (misc.GetLightSetIdx() == 1 || misc.GetLightSetIdx() == 0) {
                if (pllt.get0x2DE8() == 0) {
                    if (!dTgSiren_c::isOutOfTime()) {
                        copiedTev.GXSetTevSwapModeTable(
                            GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_GREEN, GX_CH_ALPHA
                        );
                    } else {
                        copiedTev.GXSetTevSwapModeTable(
                            GX_TEV_SWAP0, GX_CH_GREEN, GX_CH_GREEN, GX_CH_RED, GX_CH_ALPHA
                        );
                    }
                    copiedTev.DCStore(false);
                } else {
                    copiedTev.GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_BLUE, GX_CH_ALPHA);
                }
            }
        } else if (misc.GetLightSetIdx() == 1 || misc.GetLightSetIdx() == 0) {
            if (tev.IsValid()) {
                if (pllt.get0x2DE8() == 0) {
                    if (!dTgSiren_c::isOutOfTime()) {
                        tev.GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_GREEN, GX_CH_ALPHA);
                    } else {
                        tev.GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_GREEN, GX_CH_GREEN, GX_CH_RED, GX_CH_ALPHA);
                    }
                    tev.DCStore(false);
                } else {
                    tev.GXSetTevSwapModeTable(GX_TEV_SWAP0, GX_CH_RED, GX_CH_GREEN, GX_CH_GREEN, GX_CH_ALPHA);
                }
            }
        }
    }
}

static inline f32 subColor(u8 color, u8 filter, f32 brightness, f32 ratio) {
    f32 sub = ratio * (color - filter * brightness);
    if (sub > color) {
        sub = color;
    }
    return sub;
}

static inline f32 S2(f32 c, f32 f) {
    return c * f;
}
static inline f32 scaleColor(f32 color, f32 scale) {
    return color * scale;
}

static inline void blendColor(mColor &clr, u8 r, u8 g, u8 b, const dLightEnv_c &pllt) {
    u8 targetR = r;
    u8 targetG = g;
    u8 targetB = b;
    clr.r = clr.r + pllt.getField_0x2F24() * ((f32)targetR - clr.r);
    clr.g = clr.g + pllt.getField_0x2F24() * ((f32)targetG - clr.g);
    clr.b = clr.b + pllt.getField_0x2F24() * ((f32)targetB - clr.b);
}

// NONMATCHING - solo cambian registros flotantes en el escalado y la mezcla finales
static void fn_80018130(ActorLighting *info, mColor &tev, mColor &k, f32 ratio) {
    dLightEnv_c &pllt = dLightEnv_c::GetInstance();
    f32 r, g, b;
    r = pllt.GetCurrentSpf().mActorPalette.mBrightnessClr.r / 255.0f;
    g = pllt.GetCurrentSpf().mActorPalette.mBrightnessClr.g / 255.0f;
    b = pllt.GetCurrentSpf().mActorPalette.mBrightnessClr.b / 255.0f;

    if (ratio >= 0.0f) {
        mColor clr = pllt.GetCurrentSpf().mActorPalette.mDarkLightClr;
        tev.r = tev.r - subColor(tev.r, clr.r, r, ratio);
        tev.g = tev.g - subColor(tev.g, clr.g, g, ratio);
        tev.b = tev.b - subColor(tev.b, clr.b, b, ratio);

        clr = pllt.GetCurrentSpf().mActorPalette.mDarkShadowClr;
        k.r = k.r - subColor(k.r, clr.r, r, ratio);
        k.g = k.g - subColor(k.g, clr.g, g, ratio);
        k.b = k.b - subColor(k.b, clr.b, b, ratio);
    } else {
        tev.r = tev.r - -ratio * (tev.r - 32.0f * r);
        tev.g = tev.g - -ratio * (tev.g - 32.0f * g);
        tev.b = tev.b - -ratio * (tev.b - 32.0f * b);
        k.r = k.r - -ratio * (k.r - 64.0f * r);
        k.g = k.g - -ratio * (k.g - 32.0f * g);
        k.b = k.b - -ratio * (k.b - 64.0f * b);
    }

    tev.r = scaleColor(tev.r, pllt.getfield_0x2F14());
    tev.g = scaleColor(tev.g, pllt.getfield_0x2F18());
    tev.b = scaleColor(tev.b, pllt.getfield_0x2F1C());
    k.r = scaleColor(k.r, pllt.getfield_0x2F14());
    k.g = scaleColor(k.g, pllt.getfield_0x2F18());
    k.b = scaleColor(k.b, pllt.getfield_0x2F1C());

    if (info->field_0x62 == 1 && pllt.getField_0x2F20() >= 0.0f) {
        blendColor(tev, 0x5E, 0x4D, 0x49, pllt);
        blendColor(k, 0x76, 0x70, 0x6E, pllt);
    }
}

// PORT: GX - fija por material el conjunto de luces y los colores TEV/K que dan el sombreado de los actores
void setLight(m3d::smdl_c *pMdl, int lightSetIdx, ActorLighting *pLighting) {
    dLightEnv_c &pllt = dLightEnv_c::GetInstance();
    mColor tevColor = ActorLighting::getLightTev0Color();
    mColor kColor = ActorLighting::getLightTevKColor();

    bool bUnk = false;
    if (lightSetIdx == 8) {
        lightSetIdx = pLighting->getLightSetIdx();
        bUnk = true;
    }

    f32 ratio = fn_80017CF0(pLighting);
    fn_80018130(pLighting, tevColor, kColor, ratio);

    EGG::LightObject *light = m3d::getLightMgr(0)->GetLightObject(3);
    if (light != nullptr) {
        mVec3_c dir = light->GetDir();
        if (dir.y > -1.0f) {
            dir.y = -1.0f;
        }
        pLighting->setShadowTargetDir(dir);
    }

    nw4r::g3d::ResMdl resMdl = pMdl->getResMdl();
    nw4r::g3d::ScnMdl *mdl = nw4r::g3d::G3dObj::DynamicCast<nw4r::g3d::ScnMdl>(pMdl->getG3dObject());
    if (mdl != nullptr) {
        for (u32 i = 0; i < resMdl.GetResMatNumEntries(); i++) {
            nw4r::g3d::ScnMdl::CopiedMatAccess access(mdl, i);
            nw4r::g3d::ResMatMisc misc = access.GetResMatMisc(false);
            nw4r::g3d::ResTev copiedTev = access.GetResTev(false);
            nw4r::g3d::ResMat mat = resMdl.GetResMat(i);
            nw4r::g3d::ResMatTevColor clr = access.GetResMatTevColor(false);
            nw4r::g3d::ResMat mat2 = resMdl.GetResMat(i);
            nw4r::g3d::ResTev tev = mat2.GetResTev();

            if (lightSetIdx < 0 && pLighting->getLightSetIdx() < 0) {
                if (misc.GetLightSetIdx() >= 0) {
                    pLighting->mLightSetIdx = misc.GetLightSetIdx();
                    lightSetIdx = pLighting->getLightSetIdx();
                }
                if (lightSetIdx < 0) {
                    lightSetIdx = 0;
                }
            }

            unk2(mat, clr, pLighting);
            if (lightSetIdx == 6) {
                misc.SetLightSetIdx(lightSetIdx);
            }
            if (lightSetIdx != 7 && lightSetIdx != 6) {
                fn_80017F20(pLighting, misc, copiedTev, tev);
            }

            nw4r::g3d::ResMatChan chan = access.GetResMatChanEx();
            chan.GXSetChanAmbColor(GX_COLOR0, mColor(0xFF, 0xFF, 0xFF, 0xFF));

            if (misc.GetLightSetIdx() == 0) {
                if (clr.IsValid()) {
                    if (!bUnk) {
                        clr.GXSetTevColor(GX_TEVREG0, tevColor);
                        clr.GXSetTevKColor(GX_KCOLOR0, kColor);
                    }
                    clr.DCStore(false);
                    pLighting->mTev0Color = tevColor;
                    pLighting->mUseTev0 = true;
                    pLighting->mTevK0Color = kColor;
                    pLighting->mUseTevK0 = true;
                }
            } else if (misc.GetLightSetIdx() == 6) {
                if (clr.IsValid()) {
                    clr.GXSetTevColor(GX_TEVREG0, pllt.getField_0x2EF8());
                    clr.GXSetTevKColor(GX_KCOLOR0, pllt.getField_0x2EFC());
                    clr.DCStore(false);
                }
            }
        }
    } else {
        setRoomTevColors(resMdl, lightSetIdx, false);
    }
}

EGG::TextureBuffer *UnkWithWaterProc::sTexture;

void UnkWithWaterProc::fn_80018CD0() {}

// Lo dibujado hasta aquí, para lo que lo deja ver a través. La copia la hace la PICA, y solo si después alguien la enseña.
void UnkWithWaterProc::fn_80018D10() {
    if (field_0x25) {
        field_0x25 = false;
        return;
    }
    if (mList.mCount == 0) {
        return;
    }

    static EGG::CpuTexture sPantalla;
    port::Ojo ojo;
    port::ojoDe(ojo, m3d::getCurrentCamera());
    sPantalla.setWidth(EGG::Screen::GetSizeXMax());
    sPantalla.setHeight(EGG::Screen::GetSizeYMax());
    sPantalla.setFlag(EGG::CpuTexture::PANTALLA);
    swNativo();
    render::copyPicture(render::Copy::Sharp, ojo.x, ojo.y, ojo.ancho, ojo.alto);
    if (field_0x24) render::emptyPicture(); // Era la escena vista desde debajo del suelo (B400): la de verdad se dibuja ahora

    for (WaterList::Iterator it = mList.GetBeginIter(); it != mList.GetEndIter(); ++it) {
        it->calc(&sPantalla);
    }
}

void UnkWithWaterProc::fn_80018EA0(UnkWithWaterBase *thing) {
    mList.append(thing);
}

// NONMATCHING - el original no comparte la direccion del nodo final de TList entre GetBeginIter y GetEndIter
void UnkWithWaterProc::fn_80018F00(UnkWithWaterBase *thing) {
    mList.remove(thing);
}

void UnkWithWater::calc(EGG::CpuTexture *tex) {
    GXTexObj obj;
    if (tex != nullptr) {
        tex->getTexObj(&obj);
    }

    for (NodeList::Iterator it = mList.GetBeginIter(); it != mList.GetEndIter(); ++it) {
        it->apply(&obj);
    }
}

bool UnkWithWater::init(nw4r::g3d::ResTexObj &obj, GXTexMapID mapId) {
    UnkWithWaterNode *nd = new UnkWithWaterNode(obj, mapId);
    if (nd == nullptr) {
        return false;
    }
    mList.append(nd);
    return true;
}

// NONMATCHING - el original no comparte la direccion del nodo final de TList entre GetBeginIter y GetEndIter
void UnkWithWater::remove() {
    NodeList::Iterator nextIt;
    for (NodeList::Iterator it = mList.GetBeginIter(); it != mList.GetEndIter(); it = nextIt) {
        nextIt = it;
        ++nextIt;
        UnkWithWaterNode *nd = &*it;
        mList.remove(nd);
        delete nd;
    }
}

void UnkWithWaterNode::apply(const GXTexObj *obj) {
    port::imagen::pon(*mObj.GetTexObj(mMapId), *obj);
}

int EggTextureProc::entry() {
    field_0x50 = field_0x51;
    if (field_0x50) {
        field_0x51 = (f32)field_0x50 * ((f32)field_0x52 / (f32)(field_0x52 + 1));
        return m3d::scnLeaf_c::entry();
    } else {
        doRemove();
        return 0;
    }
}

bool EggTextureProc::create(int arg, int prioOpa, int prioXlu, mAllocator_c *alloc) {
    if (!UnkProc::create(prioOpa, prioXlu, alloc)) {
        return false;
    }
    field_0x4C = arg;
    return true;
}

void EggTextureProc::fn_800192F0(u8 a1, const mMtx_c &mtx, u8 a2) {
    field_0x51 = a1;
    field_0x52 = a2;
    mMtx = mtx;
}
// La estela de movimiento: la imagen de hace un paso, algo movida y transparente, encima de la de ahora. El original la guarda
// a la mitad, y a cada paso se emborrona un poco más: aquí, mirando tres sitios.
static struct {
    u8 *pixeles;
    unsigned paso;                   // El último en que se usó
    bool hay;
    native::Image imagen;
} sEstela;

void EggTextureProc::doDraw() {
    using namespace render::hand;
    if (m3d::getCurrentCameraID() == 1) {
        return;
    }

    if (sEstela.pixeles == nullptr) {
        sEstela.pixeles = static_cast<u8 *>(linearMemAlign(render::kPictureBytes, native::kGpuAlign));
        if (sEstela.pixeles == nullptr) {
            return;
        }
        native::Image &i = sEstela.imagen;
        port::imagen::vacia(i);
        i.format = native::PixelFormat::RGBA8;
        i.width = 608, i.height = 456;
        i.widthLog2 = 8, i.heightLog2 = 9;
        i.flags = native::ImageFrame, i.picture = render::kOwnPicture;
        i.dataSize = render::kPictureBytes;
        i.minFilter = i.magFilter = i.levels = 1;
        port::imagen::pixeles(i, sEstela.pixeles);
        sEstela.hay = false;
    }
    if (sEstela.hay && port::efecto::pantalla()) {
        static constexpr native::Look sLook = look({
            {mix(Image0, Image1, Fixed), keep(Raster), all(native::P_Eighth + 4)},
            {mix(Before, Image2, Fixed), keep(Before), all(native::P_Eighth + 3)},
        });
        static const f32 sSitios[3][2] = {{0.0f, 0.47f / 240}, {0.63f / 400, -0.24f / 240}, {-0.63f / 400, -0.24f / 240}};
        render::Surface s = surface(sLook, pixels(Over, NoDepth));
        bool cabe = true;
        for (int i = 0; i < 3 && cabe; i++) {
            render::Matrix *m = render::keep<render::Matrix>();
            cabe = m != nullptr;
            if (cabe) {
                std::memcpy(m, &mMtx, sizeof(*m));
                m->m[0][3] += sSitios[i][0], m->m[1][3] += sSitios[i][1];
                s.image[i] = &sEstela.imagen;
                s.texture[i] = m;
            }
        }
        if (cabe) {
            port::efecto::rectangulo(render::keepSurface(s), mColor(0xFF, 0xFF, 0xFF, field_0x50));
        }
    }
    render::keepPicture(sEstela.pixeles);
    sEstela.hay = true;
    sEstela.paso = render::step();
}

// Se llama en cada paso sin estela: la memoria se devuelve cuando la GPU ya no la lee.
void EggTextureProc::doRemove() {
    sEstela.hay = false;
    if (sEstela.pixeles != nullptr && render::step() > sEstela.paso && render::drawn(sEstela.paso)) {
        linearFree(sEstela.pixeles);
        sEstela.pixeles = nullptr;
    }
}

bool UnkProc::create(int prioOpa, int prioXlu, mAllocator_c *alloc) {
    if (!m3d::proc_c::create(alloc, nullptr)) {
        return false;
    }
    if (prioOpa >= 0) {
        setPriorityDraw(prioOpa, 0);
        setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_XLU, true);
    } else {
        setPriorityDraw(0, prioXlu);
        setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);
    }
    return true;
}

bool UnkProc::createXlu(int prioXlu, mAllocator_c *alloc) {
    if (!m3d::proc_c::create(alloc, nullptr)) {
        return false;
    }

    setPriorityDraw(0, prioXlu);
    setOption(nw4r::g3d::ScnObj::OPTION_DISABLE_DRAW_OPA, true);

    return true;
}

// PORT: GX - desplaza el rango de profundidad del viewport para dibujar por delante o por detras
void UnkDepthOffsetProc::fn_800196F0() {
    nw4r::g3d::Camera cam = m3d::getCurrentCamera();
    port::gAcerca = mEnabled ? mOffset : 0.0f;
    if (mEnabled) {
        f32 x, y, width, height, near, far;
        cam.GetViewport(&x, &y, &width, &height, &near, &far);
        GXSetViewport(x, y, width, height, near + mOffset, far + mOffset);
    } else {
        cam.GXSetViewport();
    }
}

bool UnkDepthOffsetProc::fn_80019780(f32 offset, bool enabled, int prioOpa, int prioXlu, mAllocator_c *alloc) {
    if (!UnkProc::create(prioOpa, prioXlu, alloc)) {
        return false;
    }
    mEnabled = enabled;
    mOffset = offset;
    return true;
}

bool UnkAlphaUpdateProc::fn_800197F0(bool enabled, int prioOpa, int prioXlu, mAllocator_c *alloc) {
    if (!UnkProc::create(prioOpa, prioXlu, alloc)) {
        return false;
    }
    mEnabled = enabled;
    return true;
}

// PORT: GX - activa la escritura de alfa en el framebuffer (mascara para efectos posteriores)
void UnkAlphaUpdateProc::fn_80019850() {
    port::gAlfa = mEnabled;
    EGG::StateGX::GXSetAlphaUpdate_(mEnabled != 0); // Para lo que aún pasa por GX
    if (mEnabled) {
        EGG::GlobalDrawState::onDrawFlag(2);
    } else {
        EGG::GlobalDrawState::offDrawFlag(2);
    }
}

// Un color para toda la escena (secuencias en gris o en sepia): lo claro que es cada punto, por ese color.
void XluProc::drawXlu() {
    using namespace render::hand;
    static constexpr native::Look sLook = look({
        {times(redOf(Image0), Fixed), keep(Fixed), K0},
        {timesAdd(greenOf(Image0), Fixed, Before), keep(Before), K1},
        {timesAdd(blueOf(Image0), Fixed, Before), keep(Before), K2},
        {add(Before, Fixed), keep(Before), K3},
    });
    static const native::Image sCuadro = [] {
        native::Image i;
        port::imagen::cuadro(i, render::Copy::Sharp, 608, 456);
        return i;
    }();
    static const f32 sPesos[4] = {0.257f, 0.504f, 0.098f, 16.0f / 255.0f}; // El gris de la Wii
    if (mClr.a == 0 || !port::efecto::pantalla()) {
        return;
    }
    render::copyPicture(render::Copy::Sharp, 0, 0, 400, 240);
    render::Surface s = surface(sLook, pixels(Over, NoDepth));
    s.image[0] = &sCuadro;
    for (int i = 0; i < 4; i++) {
        s.colors.konst[i][0] = mClr.r * sPesos[i] + 0.5f;
        s.colors.konst[i][1] = mClr.g * sPesos[i] + 0.5f;
        s.colors.konst[i][2] = mClr.b * sPesos[i] + 0.5f;
        s.colors.konst[i][3] = mClr.a;
    }
    port::efecto::rectangulo(render::keepSurface(s), EGG::DrawGX::WHITE);
}

bool UnkCameraAnm::fn_80019A90(nw4r::g3d::ResAnmScn anm) {
    mAnm = anm;
    mFrame = -1;
    fn_80019AE0();
    return mAnm.IsValid();
}

bool UnkCameraAnm::fn_80019AE0() {
    bool ended = mFrame >= mAnm.GetNumFrame();
    if (!ended) {
        mFrame++;
    }
    mAnm.GetResAnmCamera(0).GetAnmResult(&mResult, mFrame);
    return ended;
}

const nw4r::math::VEC3 &UnkCameraAnm::fn_80019B80() const {
    return mResult.pos;
}

const nw4r::math::_VEC3 &UnkCameraAnm::fn_80019B90() const {
    return mResult.aim.aim;
}

f32 UnkCameraAnm::fn_80019BA0() const {
    return mResult.perspFovy;
}

f32 UnkCameraAnm::fn_80019BB0() const {
    return mResult.aim.twist;
}

} // namespace d3d
