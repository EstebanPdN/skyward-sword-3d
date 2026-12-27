#include "toBeSorted/time_area_mgr.h"

#include "c/c_lib.h"
#include "c/c_math.h"
#include "d/col/bg/d_bg_s.h"
#include "d/col/c/c_m3d.h"
#include "d/d_heap.h"
#include "d/d_light_env.h"
#include "d/d_sc_game.h"
#include "d/d_stage_mgr.h"
#include "m/m3d/m3d.h"
#include "m/m_angle.h"
#include "m/m_heap.h"
#include "d/col/bg/d_bg_w_base.h"
#include "nw4r/g3d/g3d_camera.h"
#include "nw4r/g3d/g3d_obj.h"
#include "port/efecto.hpp"
#include "port/imagen.hpp"
#include "render/zone.hpp"
#include "rvl/MTX.h"
#include "rvl/OS.h"
#include "s/s_Math.h"
#include "toBeSorted/event_manager.h"
#include "toBeSorted/time_stone_base.h"

#include <algorithm>
#include <cmath>

dTimeAreaMgr_c *dTimeAreaMgr_c::sInstance;

static mColor sBorderColor(0, 0xFF, 0xFF, 0x94);
TimeStoneBase *TimeStoneBase::sActiveStone;
// The previous stone, while its area is closing
static dAcRef_c<dAcObjBase_c> sPrevStone;

// ---- Los dos tiempos ----
// El presente y el pasado de un mismo sitio están los dos en la escena. El original los dibujaba uno tras otro, en imágenes
// enteras, y los juntaba píxel a píxel con sus profundidades. Aquí cada uno se dibuja una vez y solo donde le toca: una
// imagen de la zona vista desde arriba dice, para cada punto, si cae dentro o fuera (render::zone).
extern "C" void swNativo(void);
extern "C" void *linearMemAlign(size_t bytes, size_t multiplo);

static const s32 sRedondaLog2 = 7, sRedondaLado = 1 << sRedondaLog2;
static const f32 sMargen = 1.25f; // Media imagen, en radios
static native::Image sRedonda;
static mVec3_c sCentro;
static f32 sRadio;

// El alfa baja al pasar el borde, donde vale la mitad.
static bool hazRedonda() {
    if (sRedonda.levels != 0) return true;
    u8 *p = static_cast<u8 *>(linearMemAlign(sRedondaLado * sRedondaLado, 128));
    if (p == nullptr) return false;
    port::imagen::vacia(sRedonda);
    sRedonda.format = native::PixelFormat::A8;
    sRedonda.alpha = 2;
    sRedonda.width = sRedonda.height = sRedondaLado;
    sRedonda.widthLog2 = sRedonda.heightLog2 = sRedondaLog2;
    sRedonda.dataSize = sRedondaLado * sRedondaLado;
    sRedonda.minFilter = sRedonda.magFilter = sRedonda.levels = 1;
    port::imagen::pixeles(sRedonda, p);
    for (s32 y = 0; y < sRedondaLado; y++) {
        for (s32 x = 0; x < sRedondaLado; x++) {
            const f32 medio = sRedondaLado / 2, dx = (x + 0.5f - medio) / medio * sMargen, dy = (y + 0.5f - medio) / medio * sMargen;
            const f32 dentro = 0.5f + (1.0f - std::sqrt(dx * dx + dy * dy)) * 2.0f;
            p[native::texelIndex(x, y, sRedondaLado)] = u8(255.0f * std::clamp(dentro, 0.0f, 1.0f) + 0.5f);
        }
    }
    DCStoreRange(p, sRedonda.dataSize);
    return true;
}

// Desde aquí se dibuja solo lo de fuera de la zona, solo lo de dentro, o todo.
static void parte(bool hay, bool dentro = false) {
    swNativo(); // Lo anterior, antes
    render::Zone *z = hay && sRadio > 0.0f && hazRedonda() ? render::keep<render::Zone>() : nullptr;
    if (z != nullptr) {
        mMtx_c vista, mundo;
        m3d::getCurrentCamera().GetCameraMtx(vista);
        PSMTXInverse(vista, mundo);
        const f32 por = 0.5f / (sMargen * sRadio);
        for (s32 k = 0; k < 4; k++) {
            z->fromEye.m[0][k] = mundo.m[0][k] * por + (k == 3 ? 0.5f - sCentro.x * por : 0.0f);
            z->fromEye.m[1][k] = mundo.m[2][k] * por + (k == 3 ? 0.5f - sCentro.z * por : 0.0f);
            z->fromEye.m[2][k] = k == 3 ? 1.0f : 0.0f;
        }
        z->round = &sRedonda;
        z->inside = dentro;
    }
    render::zone(z);
}

// El borde es una franja cian sobre lo que se ve del presente, pegada al suelo del pasado y de un ancho fijo en la pantalla.
// Para hallarla, el original ensancha con ocho copias la imagen de lo que es pasado. Aquí lo que se dibuja del pasado deja
// una marca en sus píxeles (render::zone), y donde no la hay, pero sí en alguno de tres sitios cercanos, hay borde. Las
// cosas del pasado van después y lo tapan: gekko.py separa sus turnos (el suelo, 0x0D; ellas, 0x0F).
namespace {

using namespace render::hand;

constexpr f32 kAncho = 0.008f; // De la pantalla
constexpr u8 kPresente = render::kZoneMark - 1; // Otra marca: lo que no es pasado, mientras se dibuja el borde
constexpr native::Look kNada = look({{keep(Raster), keep(Raster)}});
constexpr render::Surface kLimpia = marked(surface(kNada, unseen(NoDepth)), render::Marks::Unset, render::kZoneMark);
// En la copia las marcas son el rojo, y la del pasado vale la mitad.
constexpr native::Look kSinMarca = look({{keep(Raster), keep(inverse(redOf(Image0)))}});
constexpr native::Look kBorde = look({
    {keep(Raster), add(redOf(Image0), redOf(Image1))},
    {keep(Raster), doubled(add(redOf(Image2), Before))},
    {keep(Raster), times(Before, Raster)},
});

void borde(GXColor color) {
    if (!port::efecto::pantalla()) return;
    static const native::Image sMarcas = [] { native::Image i; port::imagen::cuadro(i, render::Copy::Depth, 608, 456); return i; }();
    static render::Surface sPresente = marked(surface(kSinMarca, unseen(NoDepth, native::Cull::None, native::alphaWord(native::Compare::Greater, 192))),
                                              render::Marks::Set, kPresente);
    sPresente.image[0] = &sMarcas;
    render::copyPicture(render::Copy::Depth, 0, 0, 400, 240);
    port::efecto::rectangulo(&sPresente, color);
    static const f32 sSitios[3][2] = {{0.0f, 1.0f}, {-0.866f, -0.5f}, {0.866f, -0.5f}};
    render::Surface s = marked(surface(kBorde, pixels(Over, NoDepth)), render::Marks::Clear, kPresente);
    for (s32 i = 0; i < 3; i++) {
        render::Matrix *m = render::keep<render::Matrix>();
        if (m == nullptr) return;
        *m = {{{1, 0, 0, sSitios[i][0] * kAncho}, {0, 1, 0, sSitios[i][1] * kAncho}, {0, 0, 1, 0}}};
        s.image[i] = &sMarcas;
        s.texture[i] = m;
    }
    const render::Surface *franja = render::keepSurface(s);
    port::efecto::aTrozos(0.866f * kAncho + 0.5f / 400, 0.5f * kAncho + 0.5f / 240, [&](f32 x0, f32 y0, f32 x1, f32 y1, f32 s0, f32 t0, f32 s1, f32 t1) {
        port::efecto::rectangulo(franja, color, x0, y0, x1, y1, s0, t0, s1, t1);
    });
}

} // namespace

// Abre el presente, en cuanto está el cielo.
class dTimeAreaMgrProcPresente_c : public m3d::proc_c {
public:
    bool create(mHeapAllocator_c *alloc) {
        if (!m3d::proc_c::create(alloc, nullptr)) {
            return false;
        }
        setPriorityDraw(0x04, 0);
        setOption(/* DISABLE_DRAW_XLU */ 0x07, 1);
        return true;
    }
    void drawOpa() override {
        dTimeAreaMgr_c *mgr = dTimeAreaMgr_c::GetInstance();
        sRadio = 0.0f;
        if (mgr->isField0x7A()) {
            mgr->fn_800B9880();
        }
        parte(true);
    }
};
static dTimeAreaMgrProcPresente_c sPresente;

// Ya está el suelo del pasado y faltan las cosas que hay encima.
static mColor sColorBorde;
class dTimeAreaMgrProcBorde_c : public m3d::proc_c {
public:
    bool create(mHeapAllocator_c *alloc) {
        if (!m3d::proc_c::create(alloc, nullptr)) {
            return false;
        }
        setPriorityDraw(0x0E, 0);
        setOption(/* DISABLE_DRAW_XLU */ 0x07, 1);
        return true;
    }
    void drawOpa() override {
        if (!render::zoned()) {
            return;
        }
        parte(false);
        borde(sColorBorde);
        parte(true, true);
    }
};
static dTimeAreaMgrProcBorde_c sBorde;

dTimeAreaMgr_c::dTimeAreaMgr_c()
    : mpColorTex(nullptr), mpDepthTex(nullptr), field_0x78(false), field_0x79(true), field_0x7A(true),
      mIsInLanayruMiningFacility(false) {
    sInstance = this;
}

dTimeAreaMgr_c::~dTimeAreaMgr_c() {
    sPresente.remove();
    sBorde.remove();
    sInstance = nullptr;
}

bool dTimeAreaMgr_c::init() {
    mAllocator.createFrmHeap(-1, dHeap::work1Heap.heap, "dTimeAreaMgr_c::m_allocator", 0x20, mHeap::OPT_NONE);
    sPresente.create(&mAllocator);
    sBorde.create(&mAllocator);
    mProcA.create(&mAllocator);
    mProcB.create(&mAllocator);
    mAllocator.adjustFrmHeap();
    mIsInLanayruMiningFacility = dScGame_c::isCurrentStage("D300") || dScGame_c::isCurrentStage("D300_1");
    return true;
}

void dTimeAreaMgr_c::execute() {
    if (mNewShapes.mCount != 0) {
        for (ShapeList::Iterator it = mNewShapes.GetBeginIter(); it != mNewShapes.GetEndIter();) {
            dTimeAreaShape_c *shape = &*it;
            ++it;
            mNewShapes.erase(shape);
            mShapes.append(shape);
        }
    }
    if (mShapes.mCount != 0) {
        for (ShapeList::Iterator it = mShapes.GetBeginIter(); it != mShapes.GetEndIter();) {
            dTimeAreaShape_c *shape = &*it;
            ++it;
            if (shape->shouldRemove()) {
                mShapes.erase(mShapes.MakeIter(shape));
            }
        }
    }

    if (mShapes.mCount != 0 && !dTimeAreaMgr_c::GetInstance()->isField0x78()) {
        dBgTimeFilter_c::GetInstance()->setEnabled(true);
    } else {
        dBgTimeFilter_c::GetInstance()->setEnabled(false);
    }
}

void dTimeAreaMgr_c::draw() {
    if (mShapes.mCount != 0 && !dTimeAreaMgr_c::GetInstance()->isField0x78()) {
        sPresente.entry();
        mProcA.entry();
        sBorde.entry();
        mProcB.entry();
    }
}

void dTimeAreaMgr_c::fn_800B9790(dTimeAreaShape_c *shape) {
    mNewShapes.append(shape);
}

void dTimeAreaMgr_c::fn_800B97F0() {
    mMtx_c viewMtx;
    m3d::getCurrentCamera().GetCameraMtx(viewMtx);
    for (ShapeList::Iterator it = mShapes.GetBeginIter(); it != mShapes.GetEndIter(); ++it) {
        it->calc(viewMtx);
    }
}

// La zona que parte la escena
void dTimeAreaMgr_c::fn_800B9880() {
    for (ShapeList::Iterator it = mShapes.GetBeginIter(); it != mShapes.GetEndIter(); ++it) {
        it->draw();
    }
}

f32 dTimeAreaMgr_c::checkPositionIsInPastState(s32 roomId, const mVec3_c &position, f32 *pOutDepth, f32 radius) {
    f32 ret = 0.0f;
    f32 depth;
    f32 *pDepth = pOutDepth;
    if (pOutDepth != nullptr) {
        pDepth = &depth;
    }
    for (ShapeList::Iterator it = mShapes.GetBeginIter(); it != mShapes.GetEndIter(); ++it) {
        if (!mIsInLanayruMiningFacility || roomId < 0 || roomId == it->getRoomId()) {
            f32 val = it->checkSphere(position, radius, pDepth);
            if (val > ret) {
                ret = val;
                if (pOutDepth != nullptr) {
                    *pOutDepth = depth;
                }
            }
        }
    }
    return ret;
}

s32 dTimeAreaMgr_c::fn_800B9B60(s32 roomId, const mVec3_c &position) {
    for (ShapeList::Iterator it = mShapes.GetBeginIter(); it != mShapes.GetEndIter(); ++it) {
        if (!mIsInLanayruMiningFacility || roomId < 0 || roomId == it->getRoomId()) {
            if (it->checkPoint(position)) {
                return true;
            }
        }
    }
    return false;
}

bool dTimeAreaMgr_c::fn_800B9C20(s32 roomId, const cM3dGTri &tri) {
    for (ShapeList::Iterator it = mShapes.GetBeginIter(); it != mShapes.GetEndIter(); ++it) {
        if (!mIsInLanayruMiningFacility || roomId < 0 || roomId == it->getRoomId()) {
            if (it->checkTri(tri)) {
                return true;
            }
        }
    }
    return false;
}

f32 dTimeAreaMgr_c::fn_800B9CE0(const mVec3_c &position) {
    for (ShapeList::Iterator it = mShapes.GetBeginIter(); it != mShapes.GetEndIter(); ++it) {
        f32 depth = it->getDepth(position);
        if (depth > 0.0f) {
            return depth;
        }
    }
    return 0.0f;
}

static inline bool isZeroOrLess(f32 val) {
    return val <= 0.0f || cM::isZero(val);
}

int TimeAreaStruct::check(int roomId, const mVec3_c &position, u32 pOutDepth, f32 radius, f32 step) {
    f32 target = dTimeAreaMgr_c::GetInstance()->checkPositionIsInPastState(
        roomId, position, reinterpret_cast<f32 *>(pOutDepth), radius
    );
    f32 ratio = field_0x00;
    if (field_0x08) {
        ratio = 1.0f - ratio;
        target = 1.0f - target;
        if (1.0f <= ratio) {
            field_0x04 = 3;
        }
    }

    if ((!cM::isZero(ratio) || TimeStoneBase::fn_800BBC30()) &&
        (!(ratio >= 1.0f) || !dTimeAreaMgr_c::fn_800BBD40())) {
        if (field_0x00 < target) {
            bool isZero = isZeroOrLess(field_0x00);
            s32 state = 2;
            if (isZero) {
                state = 1;
            }
            field_0x04 = state;
        } else if (target < field_0x00) {
            field_0x04 = 1.0f <= field_0x00 ? 4 : 5;
        }
        sLib::chase(&field_0x00, target, step);
    }

    if (field_0x00 <= 0.0f || cM::isZero(field_0x00)) {
        field_0x04 = 0;
    } else if (1.0 <= field_0x00) {
        field_0x04 = 3;
    }

    if (field_0x04 == 1) {
        return field_0x08 ? -1 : 1;
    }
    if (field_0x04 == 4) {
        return field_0x08 ? 1 : -1;
    }
    return 0;
}

// Se acabó el presente: empieza el pasado.
void dTimeAreaMgrProcA_c::drawOpa() {
    sColorBorde = dTimeAreaMgr_c::GetInstance()->mBorderColor;
    parte(true, true);
}

bool dTimeAreaMgrProcA_c::create(mHeapAllocator_c *alloc) {
    if (!m3d::proc_c::create(alloc, nullptr)) {
        return false;
    }

    setPriorityDraw(0x0C, 0);
    setOption(/* DISABLE_DRAW_XLU */ 0x07, 1);
    return true;
}

// Lo que sigue es de los dos tiempos.
void dTimeAreaMgrProcB_c::drawOpa() {
    const bool hay = render::zoned();
    parte(false);
    if (hay && port::efecto::pantalla()) port::efecto::rectangulo(&kLimpia, GXColor{0, 0, 0, 0});
}

bool dTimeAreaMgrProcB_c::create(mHeapAllocator_c *alloc) {
    if (!m3d::proc_c::create(alloc, nullptr)) {
        return false;
    }

    setPriorityDraw(0x13, 0);
    setOption(/* DISABLE_DRAW_XLU */ 0x07, 1);
    field_0x18.r = 0x8C;
    field_0x18.g = 0x64;
    field_0x18.b = 0x3C;
    field_0x18.a = 0x64;
    return true;
}

dTimeAreaShape_c::~dTimeAreaShape_c() {
    fn_800BB370();
}

void dTimeAreaShape_c::fn_800BB300() {
    if (!mIsRegistered) {
        dTimeAreaMgr_c::GetInstance()->fn_800B9790(this);
        registBg();
        mIsRegistered = true;
        mShouldRemove = false;
    }
}

void dTimeAreaShape_c::fn_800BB370() {
    if (mIsRegistered) {
        mShouldRemove = true;
        mIsRegistered = false;
    }
}

void dTimeAreaShape_c::fn_800BB390() {
    if (mIsRegistered) {
        releaseBg();
    }
    fn_800BB370();
}

dTimeAreaCylinder_c::~dTimeAreaCylinder_c() {
    if (mIsRegistered) {
        releaseBg();
    }
}

void dTimeAreaCylinder_c::calc(const mMtx_c &viewMtx) {
    mMtx.transS(mPosition);
    mMtx.XrotM(-0x4000);
    mMtx.scaleM(mRadius, mRadius, 25000.0f);
    MTXConcat(viewMtx, mMtx, mMtx);
}

void dTimeAreaCylinder_c::draw() {
    if (mRadius > sRadio) { // Si hay varias, la mayor
        sRadio = mRadius;
        sCentro = mPosition;
    }
}

f32 dTimeAreaCylinder_c::checkSphere(const mVec3_c &position, f32 radius, f32 *pOutDepth) {
    f32 distSq, maxDist;
    maxDist = radius + mRadius;
    nw4r::math::VEC2 diff(position.x - mPosition.x, position.z - mPosition.z);
    distSq = diff.x * diff.x + diff.y * diff.y;
    if (pOutDepth != nullptr) {
        *pOutDepth = mRadius - nw4r::math::FSqrt(distSq);
    }
    if (distSq <= maxDist * maxDist) {
        return field_0x0C;
    }
    return 0.0f;
}

// NONMATCHING - registros flotantes del producto vectorial final
bool dTimeAreaCylinder_c::checkPoint(const mVec3_c &position) {
    nw4r::math::VEC2 diff(position.x - mPosition.x, position.z - mPosition.z);
    f32 distSq = diff.x * diff.x + diff.y * diff.y;
    if (distSq < mRadius * mRadius) {
        // The cylinder is drawn with 16 sides: points near the edge are checked against the side
        f32 innerRadius = mRadius * mAng(0xF800).cos();
        if (distSq > innerRadius * innerRadius) {
            f32 inv = 1.0f / mRadius;
            f32 dy = diff.y, dx = diff.x;
            nw4r::math::VEC2 dir(dx * inv, dy * inv);
            s32 side = (cM::atan2s(dir.x, dir.y) >> 12) & 0xF;
            s32 startAngle = side << 12;
            s32 endAngle = ((side + 1) & 0xF) << 12;
            nw4r::math::VEC2 start, end;
            start.x = mAng(startAngle).sin();
            start.y = mAng(startAngle).cos();
            end.x = mAng(endAngle).sin();
            end.y = mAng(endAngle).cos();
            return (dir.y - start.y) * (end.x - start.x) - (dir.x - start.x) * (end.y - start.y) < 0.0f;
        }
        return true;
    }
    return false;
}

f32 dTimeAreaCylinder_c::getDepth(const mVec3_c &position) {
    f32 dist = mPosition.absXZTo(position);
    if (dist <= mRadius) {
        return mRadius - dist;
    }
    return 0.0f;
}

// NONMATCHING - el original calcula la direccion de a antes de copiarla (una instruccion de mas)
bool dTimeAreaCylinder_c::checkTri(const cM3dGTri &tri) {
    mVec3_c a = tri.GetPntA();
    mVec3_c b = tri.GetPntB();
    mVec3_c c = tri.GetPntC();
    const mVec3_c &rA = a;
    const mVec3_c &rB = b;
    const mVec3_c &rC = c;
    if (checkPoint(rA)) {
        return true;
    }
    if (checkPoint(rB)) {
        return true;
    }
    if (checkPoint(rC)) {
        return true;
    }

    f32 radiusSq = mRadius * mRadius;
    mVec3_c relA(a.x - mPosition.x, a.y - mPosition.y, a.z - mPosition.z);
    mVec3_c relB(b.x - mPosition.x, b.y - mPosition.y, b.z - mPosition.z);
    mVec3_c relC(c.x - mPosition.x, c.y - mPosition.y, c.z - mPosition.z);
    f32 x, z, distSq;
    if (cM3d_Len2dSqPntAndSegLine(0.0f, 0.0f, relA.x, relA.z, relB.x, relB.z, &x, &z, &distSq) && distSq < radiusSq) {
        return true;
    }
    if (cM3d_Len2dSqPntAndSegLine(0.0f, 0.0f, relB.x, relB.z, relC.x, relC.z, &x, &z, &distSq) && distSq < radiusSq) {
        return true;
    }
    if (cM3d_Len2dSqPntAndSegLine(0.0f, 0.0f, relC.x, relC.z, relA.x, relA.z, &x, &z, &distSq) && distSq < radiusSq) {
        return true;
    }
    return false;
}

void dTimeAreaCylinder_c::set(s32 roomId, mVec3_c &position, f32 radius, f32 arg) {
    mRoomId = roomId;
    mPosition = position;
    mRadius = radius;
    field_0x0C = arg;
    mBgW.fn_80353920(mPosition, mRadius, 50000.0f);
}

void dTimeAreaCylinder_c::registBg() {
    dBgS::GetInstance()->Regist(&mBgW, static_cast<dAcObjBase_c *>(nullptr));
}

void dTimeAreaCylinder_c::releaseBg() {
    dBgS::GetInstance()->Release(&mBgW);
}

TimeStoneBase::~TimeStoneBase() {
    if (sActiveStone == this) {
        sActiveStone = nullptr;
    }
    if (sPrevStone.isLinked() && sPrevStone.get() == this) {
        sPrevStone.unlink();
    }
}

bool TimeStoneBase::isActive() {
    return sActiveStone != nullptr;
}

bool TimeStoneBase::fn_800BBC30() {
    if (!isActive()) {
        return false;
    }
    return 1.0f == sActiveStone->field_0x4E8 && 1.0f == sActiveStone->mOpenRatio;
}

u16 TimeStoneBase::fn_800BBC90() {
    if (!isActive() || (sActiveStone != nullptr && sActiveStone->field_0x51B != 0)) {
        return 0;
    }
    return sActiveStone->mTransitionTimer;
}

u16 TimeStoneBase::fn_800BBCE0() {
    if (!isActive() || (sActiveStone != nullptr && sActiveStone->field_0x51B != 0)) {
        return 0;
    }
    return sActiveStone->mTransitionTime + 1;
}

bool dTimeAreaMgr_c::fn_800BBD40() {
    f32 time = TimeStoneBase::fn_800BBCE0();
    f32 timer = TimeStoneBase::fn_800BBC90();
    if (TimeStoneBase::isActive()) {
        return 0.0f != time && timer < time - 1.0f && 0.0f != timer;
    }
    return false;
}

static inline bool checkField0x51E(TimeStoneBase *stone) {
    return stone != nullptr && stone->getField_0x51E();
}

static inline bool checkPrevStone() {
    return sPrevStone.get() != nullptr && static_cast<TimeStoneBase *>(sPrevStone.get())->getField_0x51E();
}

bool dTimeAreaMgr_c::fn_800BBE00() {
    return fn_800BBD40() || checkField0x51E(TimeStoneBase::getActiveStone()) ||
           checkPrevStone();
}

void TimeStoneBase::setActiveStone() {
    if (sActiveStone != this) {
        clearCurrActive();
        sActiveStone = this;
    }
}

void TimeStoneBase::fn_800BBEF0() {
    if (sActiveStone == this) {
        clearCurrActive();
    }
}

void TimeStoneBase::clearCurrActive() {
    if (sActiveStone != nullptr) {
        sActiveStone->vt_0x80();
        if (!sPrevStone.isLinked()) {
            sPrevStone.link(sActiveStone);
        }
        sActiveStone = nullptr;
    }
}

void TimeStoneBase::activate() {
    setActiveStone();
    if (field_0x51B == 0) {
        mArea.fn_800BB300();
        mArea.set(mRoomID, mPosition, 0.0f, 0.0f);
    }
    if (sPrevStone.isLinked()) {
        sPrevStone.unlink();
    }
    field_0x4FC = 0.0f;
    field_0x514 = 1;
    field_0x51D = 5;
    mTransitionTimer = 0;
    mTransitionTime = 1.0f / mOpenSpeed;
    EventManager::setFlagSafe(0x400000);
}

void TimeStoneBase::fn_800BC060() {
    bool bWait = false;
    if (isFullyOpen() && 1.0f == mOpenRatio) {
        if (sLib::calcTimer(&mTimer) != 0 && field_0x519 == 0) {
            bWait = true;
        }
    }
    if (mTimer == 0 && mTime != 0) {
        mIsClosing = true;
    }

    f32 target = mIsClosing ? 0.0f : 1.0f;
    f32 speed = mIsClosing ? mCloseSpeed : mOpenSpeed;
    speed *= mSpeedScale;
    if (sActiveStone != this && mIsClosing) {
        speed *= 3.0f;
    }
    if (!bWait && sLib::calcTimer(&field_0x51C) == 0) {
        sLib::chase(&mOpenRatio, target, speed);
    }
    fn_800BC6F0();

    f32 step = 0.04f;
    if (sActiveStone != this && mIsClosing) {
        step *= 5.0f;
        if (sActiveStone != nullptr) {
            sActiveStone->field_0x51C = 5;
        }
    }
    target = cM::isZero(mOpenRatio) ? 0.0f : 1.0f;
    if (sLib::calcTimer(&field_0x51C) == 0) {
        sLib::chase(&field_0x4E8, target, step);
    }
    f32 maxRadius = mMaxRadius;
    if (sLib::calcTimer(&field_0x51C) == 0) {
        sLib::chase(&mRadius, maxRadius, 20.0f);
    }

    f32 ease = cLib::easeInOut(field_0x4E8, 3.0f);
    if (!cM::isZero(ease)) {
        f32 radius = mRadius * ease;
        radius *= mOpenRatio;
        if (field_0x51B == 0 && sLib::calcTimer(&field_0x51C) == 0) {
            mArea.set(mRoomID, mPosition, radius, ease);
        }
        mCurrentRadius = radius;
    }

    dTimeAreaMgr_c::GetInstance()->setBorderColor(sBorderColor);
    if (field_0x51B == 0) {
        fn_800BC460();
        dLightEnv_c::GetPInstance()->set0x35B0(field_0x4FC);
    }
}

void TimeStoneBase::changeActiveState(const f32 &openSpeed, const f32 &closeSpeed) {
    static u32 sTime = 0;
    mIsClosing = !mIsClosing;
    mTime = mTimer = sTime;
    mOpenSpeed = openSpeed;
    mCloseSpeed = closeSpeed;
    mSpeedScale = 1.0f;
}

void TimeStoneBase::fn_800BC390() {
    if (field_0x51B == 0) {
        mArea.set(mRoomID, mPosition, 0.0f, 0.0f);
        mArea.fn_800BB390();
    }
    fn_800BBEF0();
    field_0x519 = 0;
}

void TimeStoneBase::fn_800BC400(
    const f32 &radius, const u32 &time, const f32 &openSpeed, const f32 &closeSpeed, const f32 &speedScale, u8 arg
) {
    mRadius = mMaxRadius = radius;
    mTime = mTimer = time;
    mOpenSpeed = openSpeed;
    mCloseSpeed = closeSpeed;
    mSpeedScale = speedScale;
    mOpenRatio = 0.0f;
    mIsClosing = false;
    field_0x519 = 0;
    field_0x51A = 0;
    field_0x51B = arg;
    field_0x4E8 = 0.0f;
}

void TimeStoneBase::fn_800BC460() {
    f32 maxVal = 0.7f;
    u8 time = 35;
    switch (field_0x514) {
        case 0:
            if (mIsClosing && cM::isZero(field_0x4FC)) {
                field_0x51D = 5;
                field_0x514 = 1;
            }
            break;
        case 1:
            if (sLib::chase(&field_0x4FC, maxVal, maxVal / 3.0f) && sLib::calcTimer(&field_0x51D) == 0) {
                field_0x514 = 2;
                field_0x51D = time;
            }
            break;
        case 2:
            field_0x4FC = maxVal * cLib::easeIn(static_cast<f32>(field_0x51D) / static_cast<f32>(time), 2.0f);
            sLib::calcTimer(&field_0x51D);
            if (cM::isZero(field_0x4FC)) {
                if (mIsClosing) {
                    field_0x514 = 3;
                } else {
                    field_0x514 = 0;
                }
            }
            break;
    }
}

void TimeStoneBase::fn_800BC5D0() {
    mTransitionTimer = mTransitionTime;
    mRadius = mMaxRadius;
    field_0x4E8 = 1.0f;
    mOpenRatio = 1.0f;
    field_0x4FC = 0.0f;
    field_0x514 = 0;
    mArea.set(mRoomID, mPosition, mRadius, field_0x4E8);
}

void TimeStoneBase::fn_800BC610() {
    mTransitionTimer = 0;
    mRadius = 0.0f;
    mOpenRatio = 0.0f;
    mArea.set(mRoomID, mPosition, 0.0f, 0.0f);
}

void TimeStoneBase::fn_800BC640() {
    if (!cM::isZero(field_0x4E8)) {
        f32 radius = mRadius * field_0x4E8;
        radius *= mOpenRatio;
        if (field_0x51B == 0 && sLib::calcTimer(&field_0x51C) == 0) {
            mArea.set(mRoomID, mPosition, radius, field_0x4E8);
        }
    }
}

void TimeStoneBase::fn_800BC6F0() {
    bool bDone = false;
    if (!mIsClosing) {
        if (mTransitionTimer == 0) {
            field_0x51E = 60;
            mTransitionTime = 1.0f / mOpenSpeed;
        }
        mTransitionTimer++;
        if (mTransitionTimer > mTransitionTime) {
            mTransitionTimer = mTransitionTime;
        }
        if (mTransitionTimer == mTransitionTime) {
            bDone = true;
            EventManager::unsetFlagSafe(0x400000);
        }
    } else {
        if (mTransitionTimer == mTransitionTime) {
            field_0x51E = 60;
            mTransitionTime = 1.0f / mCloseSpeed;
            mTransitionTimer = mTransitionTime;
            EventManager::setFlagSafe(0x400000);
        }
        if (sLib::calcTimer(&mTransitionTimer) == 0) {
            bDone = true;
        }
    }
    if (bDone) {
        sLib::calcTimer(&field_0x51E);
    }
}

void TimeStoneBase::fn_800BC8A0() {
    if (sPrevStone.get() == this && sLib::calcTimer(&field_0x51E) == 0) {
        sPrevStone.unlink();
    }
}
