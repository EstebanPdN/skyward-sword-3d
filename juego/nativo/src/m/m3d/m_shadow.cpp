#include "m/m3d/m_shadow.h"

#include "c/c_math.h"
#include "m/m_mtx.h"
#include "m/m_sphere.h"
#include "m/m_vec.h"
#include "nw4r/g3d/g3d_scnmdlsmpl.h"
#include "port/dibujo.hpp"
#include "port/imagen.hpp"
#include "render/hand.hpp"

#include <cmath>

// All of this is completely made up, as we don't have symbols for this TU
// (contrary to the rest of m3d and most of nw4r::g3d)

extern "C" void swNativo(void);

namespace m3d {

mShadow_c *mShadow_c::sInstance;

namespace {

using namespace render::hand;

// ---- Las siluetas ----
// El motor tiene ocho imágenes pequeñas para lo que da sombra. En cada una caben cuatro siluetas, una en cada canal. Se
// dibujan en la última y de ahí pasan a la suya con el borde ablandado; si hacen falta las ocho, esa se queda como está.

const u32 kPerImage = 4;
const u32 kMostOutlines = render::kSilhouettes * kPerImage;
const u32 kHard = render::kSilhouettes - 1;

constexpr Arg channelOf(Arg image, u32 channel) {
    return channel == 0 ? redOf(image) : channel == 1 ? greenOf(image) : channel == 2 ? blueOf(image) : image;
}
constexpr native::PixelState onlyChannel(u32 channel, u32 blend) {
    native::PixelState p = pixels(Opaque, NoDepth);
    p.blend = blend;
    p.depth = 0x100u << channel; // native::kWriteColor y kWriteAlpha, bit a bit
    return p;
}

constexpr native::Look kWhole = look({{keep(Fixed), keep(Fixed), Full}});
constexpr native::Look kRoundWhole = look({{keep(alphaOf(Image0)), keep(Image0)}});
constexpr render::Surface kOutlines[kPerImage] = {
    surface(kWhole, onlyChannel(0, native::kNoBlend)), surface(kWhole, onlyChannel(1, native::kNoBlend)),
    surface(kWhole, onlyChannel(2, native::kNoBlend)), surface(kWhole, onlyChannel(3, native::kNoBlend))
};

// ---- En el suelo ----

constexpr native::PixelState kGround = pixels(Over, DepthTested, native::Cull::None, native::alphaWord(native::Compare::Greater, 1));

// El borde de una silueta va a escalones. El original lo ablandaba con la media de ocho sitios cercanos; aquí, tres al
// pasarla de imagen y otros tres en el suelo, girados: nueve en total. Cada uno suma su parte. De las ocho del original,
// una no sumaba nada: por eso una sombra nunca llega a su alfa.
constexpr native::Look outlineLook(u32 channel) {
    return look({{keep(Raster), times(Raster, channelOf(Image0, channel))},
                 {keep(Before), timesAdd(Raster, channelOf(Image1, channel), Before)},
                 {keep(Before), timesAdd(Raster, channelOf(Image2, channel), Before)}});
}
constexpr native::Look kOutlineLook[kPerImage] = {outlineLook(0), outlineLook(1), outlineLook(2), outlineLook(3)};
constexpr native::Look kSoftenLook = look({{times(Raster, Image0), times(Raster, Image0)},
                                           {timesAdd(Raster, Image1, Before), timesAdd(Raster, Image1, Before)},
                                           {timesAdd(Raster, Image2, Before), timesAdd(Raster, Image2, Before)}});
constexpr native::Look kImageLook = look({{keep(Raster), times(Raster, Image0)}});
constexpr native::Look kGreyLook = look({{keep(Raster), times(Raster, redOf(Image0))}});

constexpr f32 kTexel = 1.0f / render::kSilhouetteSize;
constexpr f32 kEmpty = 3.0f * kTexel; // Lo que queda vacío junto a los bordes: al lado hay otra
constexpr render::Matrix tap(f32 s, f32 t) { // En puntos. La imagen del motor tiene dos siluetas a lo ancho y cuatro a lo alto
    return {{{1, 0, 0, s / 256}, {0, 1, 0, t / 512}, {0, 0, 1, 0}}};
}
constexpr render::Matrix kSoftenTaps[3] = {tap(1.0f, 0.0f), tap(-0.5f, 0.866f), tap(-0.5f, -0.866f)};
constexpr render::Matrix kTaps[3] = {tap(0.0f, -1.0f), tap(0.866f, 0.5f), tap(-0.866f, 0.5f)};

render::Surface sOutlineGround[kPerImage], sSoften; // Con la imagen del motor, que se sabe al arrancar
render::Surface sRoundGround, sRoundInOutline[kPerImage];
native::Image sRound;

// ---- La mancha redonda ----

const u32 kRoundLog2 = 5, kRoundSize = 1 << kRoundLog2;

// Apagándose hacia fuera como la del disco, que es de 8 x 8 y muy basta.
void makeRound(u8 *pixels) {
    port::imagen::vacia(sRound);
    sRound.format = native::PixelFormat::A8;
    sRound.alpha = 2;
    sRound.width = sRound.height = kRoundSize;
    sRound.widthLog2 = sRound.heightLog2 = kRoundLog2;
    sRound.dataSize = kRoundSize * kRoundSize;
    sRound.minFilter = sRound.magFilter = sRound.levels = 1;
    port::imagen::pixeles(sRound, pixels);
    for (u32 y = 0; y < kRoundSize; y++) {
        for (u32 x = 0; x < kRoundSize; x++) {
            const f32 dx = (x + 0.5f) / (kRoundSize / 2) - 1.0f, dy = (y + 0.5f) / (kRoundSize / 2) - 1.0f;
            const f32 out = (std::sqrt(dx * dx + dy * dy) - 0.1f) / 0.8f;
            const f32 r = out < 0.0f ? 0.0f : out > 1.0f ? 1.0f : out;
            pixels[native::texelIndex(x, y, kRoundSize)] = u8(255.0f * (1.0f - r * r * (3.0f - 2.0f * r)) + 0.5f);
        }
    }
    DCStoreRange(pixels, sRound.dataSize);
}

void makeSurfaces() {
    for (u32 i = 0; i < kPerImage; i++) {
        render::Surface &s = sOutlineGround[i];
        s = surface(kOutlineLook[i], kGround);
        for (u32 k = 0; k < 3; k++) s.image[k] = render::silhouettes(), s.texture[k] = &kTaps[k];
        // Junto a otras siluetas de la misma sombra cuenta la más oscura.
        const u32 lighter = native::blendWord(native::Factor::One, native::Factor::One) | 4u | 4u << 8;
        sRoundInOutline[i] = surface(kRoundWhole, onlyChannel(i, lighter));
        sRoundInOutline[i].image[0] = &sRound;
    }
    sSoften = surface(kSoftenLook, pixels(Opaque, NoDepth));
    for (u32 k = 0; k < 3; k++) sSoften.image[k] = render::silhouettes(), sSoften.texture[k] = &kSoftenTaps[k];
    sRoundGround = surface(kImageLook, kGround);
    sRoundGround.image[0] = &sRound;
}

// Lo que se acaba de dibujar en la imagen `kHard`, a la suya.
void soften(u32 image) {
    if (image == kHard) {
        return;
    }
    render::picture(); // Con esto acaba de dibujarse lo que ahora se lee
    render::silhouette(image);
    render::Vertex *v = render::quads<render::Vertex>(&sSoften, render::eye());
    for (u32 i = 0; i < 4; i++) {
        const f32 s = i == 1 || i == 2 ? 1.0f - kEmpty : kEmpty, t = i >= 2 ? 1.0f - kEmpty : kEmpty;
        const render::Place place = render::inSilhouette(kHard, s, t);
        v[i] = {2.0f * s - 1.0f, 1.0f - 2.0f * t, -0.5f, place.s, place.t, {0x55, 0x55, 0x55, 0x55}};
    }
}

} // namespace

mShadow_c::~mShadow_c() {
    remove();
}

void mShadow_c::drawOpa() {
    if (field_0x66) {
        beforeDraw();
        mShadowChild_c *child = static_cast<mShadowChild_c *>(nw4r::ut::List_GetFirst(&mList));
        while (child != nullptr) {
            child->draw();
            child = static_cast<mShadowChild_c *>(nw4r::ut::List_GetNext(&mList, child));
        }
        afterDraw();
    }
}

void mShadow_c::create(int count, u8 unk1, int maxOutlines, u32 drawOpaPriority, nw4r::g3d::ResMdl mdl) {
    mAllocator.attach(mpHeap, 0x20);
    proc_c::create(&mAllocator, nullptr);
    mpRoundPixels = mpHeap->alloc(kRoundSize * kRoundSize, 0x80);
    if (mpRoundPixels != nullptr) {
        makeRound(static_cast<u8 *>(mpRoundPixels));
    }
    makeSurfaces();

    mShadowChild_c *childs = new (mpHeap, 0x04) mShadowChild_c[count];
    mpChilds = childs;
    for (int i = 0; i < count; i++) {
        childs->create(unk1, mpHeap);
        childs++;
    }

    setPriorityDraw(drawOpaPriority, 0);
    setOption(/* DISABLE_DRAW_XLU */ 0x07, 1);

    mChildCount = count;
    mFreeChildIdx = 0;
    // El original las guardaba de tres en tres
    maxOutlines = (maxOutlines + 2) / 3 * 3;
    mMaxOutlines = maxOutlines < int(kMostOutlines) ? maxOutlines : kMostOutlines;
    mNumOutlines = 0;
}

void mShadow_c::remove() {
    if (mpHeap != nullptr) {
        if (mpChilds != nullptr) {
            delete[] mpChilds;
            mpChilds = nullptr;
        }

        if (mpRoundPixels != nullptr) {
            render::waitDrawn(render::lastUse());
            port::imagen::vacia(sRound);
            mpHeap->free(mpRoundPixels);
            mpRoundPixels = nullptr;
        }

        scnLeaf_c::remove();
        mpHeap = nullptr;
    }
}

void mShadow_c::reset() {
    mShadowChild_c *iter = static_cast<mShadowChild_c *>(nw4r::ut::List_GetFirst(&mList));
    while (iter != nullptr) {
        iter->mNumLeaves = 0;
        iter->mOutline = mShadowChild_c::NO_OUTLINE;
        mShadowCircle_c *circle = iter->mpCircle;
        iter->mpCircle = nullptr;
        circle->mpChild = nullptr;
        iter = static_cast<mShadowChild_c *>(nw4r::ut::List_GetNext(&mList, iter));
    }
    mFreeChildIdx = 0;
    mNumOutlines = 0;
    nw4r::ut::List_Init(&mList, 4);
}

bool mShadow_c::addCircle(mShadowCircle_c *circle, u32 priority, bool isMdl) {
    if (circle->mpChild != nullptr) {
        // Already linked, OK
        return true;
    }

    mShadowChild_c *childPtr;
    if (mFreeChildIdx < mChildCount && (!isMdl || mNumOutlines < mMaxOutlines)) {
        // There are free entries in our buffer, so just add a new child
        childPtr = &mpChilds[mFreeChildIdx];
        if (mFreeChildIdx++ == 0) {
            entry();
        }

        if (isMdl) {
            mNumOutlines++;
        }
    } else {
        // There are no free entries in our buffer, so replace an existing entry?
        childPtr = static_cast<mShadowChild_c *>(nw4r::ut::List_GetLast(&mList));
        if (priority >= childPtr->mPriorityMaybe) {
            return false;
        }

        if (isMdl) {
            if (mNumOutlines >= mMaxOutlines) {
                while (childPtr->mNumLeaves == 0) {
                    childPtr = static_cast<mShadowChild_c *>(nw4r::ut::List_GetPrev(&mList, childPtr));
                    if (priority >= childPtr->mPriorityMaybe) {
                        return false;
                    }
                }
            } else {
                mNumOutlines++;
            }
        }
        childPtr->mNumLeaves = 0;
        childPtr->mpCircle->mpChild = nullptr;
        nw4r::ut::List_Remove(&mList, childPtr);
    }

    circle->mpChild = childPtr;
    childPtr->mpCircle = circle;
    childPtr->mPriorityMaybe = priority;
    mShadowChild_c *iter = static_cast<mShadowChild_c *>(nw4r::ut::List_GetFirst(&mList));
    if (iter == nullptr) {
        nw4r::ut::List_Append(&mList, childPtr);
        return true;
    } else {
        do {
            if (childPtr->mPriorityMaybe < iter->mPriorityMaybe) {
                nw4r::ut::List_Insert(&mList, iter, childPtr);
                return true;
            }
            iter = static_cast<mShadowChild_c *>(nw4r::ut::List_GetNext(&mList, iter));
        } while (iter != nullptr);
        nw4r::ut::List_Append(&mList, childPtr);
    }

    return true;
}

bool mShadow_c::drawMdl(
    mShadowCircle_c *circle, u32 priority, scnLeaf_c &mdl, const mSphere_c &sph, mVec3_c &pos, mColor color, u32 param9,
    f32 dist
) {
    if (!addCircle(circle, priority, true)) {
        return false;
    }

    mShadowChild_c *child = circle->mpChild;
    child->set(pos, dist, color);
    child->set0x154(param9);
    return child->addMdl(mdl, sph);
}

bool mShadow_c::addMdlToCircle(mShadowCircle_c *circle, scnLeaf_c &mdl, const mSphere_c &sph) {
    if (circle->mpChild == nullptr) {
        return false;
    }
    return circle->mpChild->addMdl(mdl, sph);
}

void mShadow_c::removeCircle(mShadowCircle_c *circle) {
    mShadowChild_c *child = circle->mpChild;
    if (child == nullptr) {
        return;
    }
    circle->mpChild = nullptr;
    child->mpCircle = nullptr;
    nw4r::ut::List_Remove(&mList, child);
}

bool mShadow_c::drawTexObj(
    mShadowCircle_c *circle, u32 priority, const GXTexObj *texObj, const mMtx_c &mtx, const mSphere_c &sph,
    mVec3_c &pos, mColor color, u32 param9, f32 dist
) {
    if (!addCircle(circle, priority, false)) {
        return false;
    }

    mShadowChild_c *child = circle->mpChild;
    child->set(pos, dist, color);
    child->set0x154(param9);
    return child->setGeom(texObj, mtx, sph);
}

// Las siluetas de todo lo que da sombra, antes de dibujar la escena.
void mShadow_c::drawAllShadows() {
    u32 count = 0;
    for (mShadowChild_c *iter = static_cast<mShadowChild_c *>(nw4r::ut::List_GetFirst(&mList)); iter != nullptr;
         iter = static_cast<mShadowChild_c *>(nw4r::ut::List_GetNext(&mList, iter))) {
        iter->updateMtx();
        iter->mOutline = mShadowChild_c::NO_OUTLINE;
        if (iter->mNumLeaves == 0 || count >= kMostOutlines) {
            continue;
        }
        if (count == 0) {
            swNativo();
        }
        if (count % kPerImage == 0) {
            if (count != 0) {
                soften(count / kPerImage - 1);
                render::picture();
            }
            render::silhouette(kHard);
        }
        iter->mOutline = count++;
        iter->drawMdl();
    }
    if (count != 0) {
        soften((count - 1) / kPerImage);
        render::picture();
    }
}

void mShadow_c::create(const mShadowCircleConfig *config, nw4r::g3d::ResMdl mdl, EGG::Heap *heap) {
    mShadow_c::sInstance = new (heap, 0x04) mShadow_c(heap);
    mShadow_c::GetInstance()->create(
        config->count, config->unk1, config->unk2, config->drawOpaPriority, mdl
    );
}

void mShadow_c::beforeDraw() {
    if (mpCallback != nullptr) {
        mpCallback->beforeDraw();
    }
}

void mShadow_c::draw(mFrustum_c &frustum, u32 unk) {
    if (mpCallback != nullptr) {
        mpCallback->draw(frustum, unk);
    }
}

void mShadow_c::afterDraw() {
    if (mpCallback != nullptr) {
        mpCallback->afterDraw();
    }
}

void mShadow_c::destroy() {
    if (mShadow_c::sInstance != nullptr) {
        mShadow_c::GetInstance()->remove();
        delete mShadow_c::sInstance;
        mShadow_c::sInstance = nullptr;
    }
}

mShadowChild_c::~mShadowChild_c() {
    if (mpCircle != nullptr) {
        mpCircle->mpChild = nullptr;
        mpCircle = nullptr;
    }

    if (mpLeaves != nullptr) {
        mpHeap->free(mpLeaves);
        mpLeaves = nullptr;
    }
}

bool mShadowChild_c::create(u8 maxNum, EGG::Heap *heap) {
    if ((mpLeaves = static_cast<scnLeaf_c **>(heap->alloc(maxNum * sizeof(scnLeaf_c *), 0x04))) == nullptr) {
        return false;
    }
    mpHeap = heap;
    mMaxNumLeaves = maxNum;
    return true;
}

void mShadowChild_c::set(const mVec3_c &pos, f32 dist, mColor color) {
    mPositionMaybe = pos;
    mOffsetMaybe = dist;
    mShadowColor = color;
}

bool mShadowChild_c::addMdl(scnLeaf_c &mdl, const mSphere_c &sph) {
    if (!(mNumLeaves < mMaxNumLeaves)) {
        return false;
    }

    mMtx_c mtx;
    if (mdl.getType() == 0) {
        mdl.getLocalMtx(mtx);
    } else {
        mtx.copyFrom(static_cast<mCustomShadow_c &>(mdl).mMtx);
    }

    mSphere_c tempSph = sph;
    MTXMultVec(mtx, tempSph.mCenter, tempSph.mCenter);

    if (mNumLeaves == 0) {
        mBoundSph = tempSph;
    } else {
        mBoundSph.merge(tempSph);
    }
    mpLeaves[mNumLeaves++] = &mdl;
    return true;
}

bool mShadowChild_c::setGeom(const GXTexObj *texObj, const mMtx_c &mtx, const mSphere_c &sph) {
    mBoundSph = sph;
    MTXMultVec(mtx.m, mBoundSph.mCenter, mBoundSph.mCenter);
    // Sin imagen, la mancha redonda
    if (texObj != nullptr && port::imagen::es(*texObj)) {
        port::imagen::pon(mTexObj, *texObj);
    } else {
        port::imagen::vacia(mTexObj);
    }
    return true;
}

void mShadowChild_c::updateMtx() {
    field_0x13C = mBoundSph.getRadius();
    mVec3_c pos = mBoundSph.getCenter();
    mVec3_c target = pos + mPositionMaybe * mOffsetMaybe;
    pos -= mPositionMaybe * mBoundSph.getRadius();
    f32 diff = target.squareDistanceToXZ(pos);
    mMtx_c mtx;
    C_MTXLookAt(mtx, pos, cM::isZero(diff) ? mVec3_c::Ez : mVec3_c::Ey, target);

    f32 f = field_0x13C;
    mFrustum.set(f, -f, -f, f, f, f + GetOffset(), mtx, true);
}

void mShadowChild_c::drawMdl() {
    // De frente y sin perspectiva. Todo queda a la misma profundidad: aquí no hace falta, y así nada se corta.
    const f32 scale = 1.0f / field_0x13C;
    const f32 proj[4][4] = {{scale, 0, 0, 0}, {0, scale, 0, 0}, {0, 0, 0, -0.5f}, {0, 0, 0, 1}};
    render::camera(render::Slot::Shadows, reinterpret_cast<const render::Matrix &>(mFrustum.mView), proj);

    const u32 channel = mOutline % kPerImage;
    for (scnLeaf_c **leaf = &mpLeaves[mNumLeaves - 1]; leaf >= &mpLeaves[0]; leaf--) {
        if ((*leaf)->getType() != 0) {
            // this happens with bomb bag
            static_cast<mCustomShadow_c *>(*leaf)->draw(mFrustum.mView, channel);
            continue;
        }
        nw4r::g3d::ScnMdlSimple *mdl =
            nw4r::g3d::G3dObj::DynamicCast<nw4r::g3d::ScnMdlSimple>((*leaf)->getG3dObject());
        if (mdl != nullptr) {
            port::modelo::silueta(*mdl, &kOutlines[channel]);
        }
    }
}

// Deja preparado con qué se pinta esta sombra y busca el suelo donde cae.
void mShadowChild_c::draw() {
    mShadow_c *mgr = mShadow_c::GetInstance();
    mShadowBrush_c &brush = mgr->mBrush;
    brush.mTint = mShadowColor;
    if (mNumLeaves != 0) {
        if (mOutline == NO_OUTLINE) {
            return;
        }
        brush.mpSurface = &sOutlineGround[mOutline % kPerImage];
        brush.mOutline = mOutline / kPerImage;
        brush.mEdge = 0.5f * kEmpty;
        brush.mTint.a = (mShadowColor.a * 7 + 12) / 24; // 7/8 de su alfa, entre tres sitios
    } else {
        brush.mOutline = -1;
        brush.mEdge = 0.0f;
        brush.mpSurface = &sRoundGround;
        const native::Image &image = port::imagen::de(mTexObj);
        if (image.data != 0) {
            const bool grey = image.alpha != 0 && (image.format == native::PixelFormat::L8 || image.format == native::PixelFormat::L4);
            render::Surface s = surface(grey ? kGreyLook : kImageLook, kGround);
            s.image[0] = port::imagen::guarda(image);
            brush.mpSurface = render::keepSurface(s);
        }
    }
    if (brush.mTint.a == 0) {
        return;
    }
    Mtx mtx;
    C_MTXLightOrtho(mtx, field_0x13C, -field_0x13C, -field_0x13C, field_0x13C, 0.5f, -0.5f, 0.5f, 0.5f);
    MTXConcat(mtx, mFrustum.mView.m, mtx);
    MTXCopy(mtx, brush.mToImage.m);
    mgr->draw(mFrustum, field_0x154);
}

mShadowCircle_c::~mShadowCircle_c() {
    mShadow_c::GetInstance()->removeCircle(this);
}

mCustomShadow_c::~mCustomShadow_c() {}

int mCustomShadow_c::getType() const {
    return 0x2;
}

void mCustomShadow_c::draw(const mMtx_c &view, u32 channel) {
    mMtx_c place;
    calc(view, place);
    // La forma del disco es un cuadro de 100 x 100 con la mancha
    drawRound(mVec3_c(place(0, 3), place(1, 3), place(2, 3)), 50.0f * field_0x4C, channel);
}

// En una silueta, con el centro visto desde la luz.
void mCustomShadow_c::drawRound(const mVec3_c &center, f32 radius, u32 channel) {
    render::Vertex *v = render::quads<render::Vertex>(&sRoundInOutline[channel], render::eye(), 1);
    for (u32 i = 0; i < 4; i++) {
        const f32 s = i == 1 || i == 2 ? 1.0f : 0.0f, t = i >= 2 ? 1.0f : 0.0f;
        v[i] = {center.x + (2.0f * s - 1.0f) * radius, center.y + (1.0f - 2.0f * t) * radius, center.z, s, t, {0xFF, 0xFF, 0xFF, 0xFF}};
    }
}

void mCustomShadow_c::calc(mMtx_c mtx, mMtx_c &mtx2) const {
    mVec3_c trans;
    mtx2.copyFrom(mMtx);
    mVec3_c offset(0.0f, field_0x48, 0.0f);
    MTXMultVec(mtx2, offset, trans);
    MTXMultVec(mtx, trans, trans);

    MTXTrans(mtx2, trans.x, trans.y, trans.z);

    mMtx_c scaleMtx;
    MTXScale(scaleMtx, field_0x4C, field_0x4C, field_0x4C);
    MTXConcat(mtx2, scaleMtx, mtx2);
}

} // namespace m3d
