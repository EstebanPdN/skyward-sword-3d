#include "toBeSorted/d_unk_mdl_stuff_3.h"

#include "d/d_sc_game.h"
#include "d/t/d_t_siren.h"
#include "m/m3d/m3d.h"
#include "m/m_vec.h"
#include "nw4r/g3d/g3d_scnmdlsmpl.h"
#include "port/dibujo.hpp"
#include "port/efecto.hpp"
#include "port/imagen.hpp"
#include "port/modelo.hpp"
#include "rvl/OS.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>

using namespace port::efecto;

// La imagen por el doble de la luz de sus vértices; el color de la línea va después, sobre lo que ya no pasa de blanco.
static constexpr native::Look sCuerdaLook = mano::fogged(mano::look(
    {{mano::doubled(mano::times(mano::Raster, mano::Image0)), mano::times(mano::Raster, mano::Image0)},
     {mano::times(mano::Before, mano::Fixed), mano::keep(mano::Before), mano::C1}}
));
// Lo mismo, y encima la luz que no pasa por la imagen, que va en el alfa de los vértices.
static constexpr native::Look sPielLook = mano::fogged(mano::look(
    {{mano::doubled(mano::times(mano::Raster, mano::Image0)), mano::keep(mano::Raster)},
     {mano::add(mano::Before, mano::alphaOf(mano::Raster)), mano::keep(mano::Before)}}
));
static constexpr native::PixelState sSolida = mano::pixels(mano::Opaque, mano::DepthWritten);

static inline u8 por(int a, int b) {
    return (a * b + 127) / 255;
}

// Cuerdas, lianas, látigo... Una línea es una cinta de cara a la cámara con las normales de un cilindro: de canto a canto, el
// original recorre la bola de luz (LightTexture) entera pasando por su centro. Aquí hay un color por canto: la media de su mitad.
static GXColor mitad(const char *bola, const mVec3_c &normal) {
    const GXColor a = esfera(bola, normal, 0.25f), b = esfera(bola, normal, 0.75f);
    return {u8((a.r + b.r) / 2), u8((a.g + b.g) / 2), u8((a.b + b.b) / 2), 255};
}

static std::optional<Luz> sLuzCuerda; // Las cuerdas usan el conjunto 1, no el de drawLines()

void dBlineMat1_c::setupGX(bool bTransparent) {
    const native::Image *image = imagen(mpTex);
    const auto *line = static_cast<const m3d::bline_c *>(nw4r::ut::List_GetNext(&mLines, nullptr));
    sSurface = nullptr;
    if (image && line && escena()) {
        sLuzCuerda.emplace(1);
        sSurface = superficie(sCuerdaLook, bTransparent ? mezcla(mano::DepthTested) : sSolida, image, line->mColor, true);
    }
}

GXColor dBlineMat1_c::shade(const Luz &, const mVec3_c &pos, const mVec3_c &normal, GXColor color) const {
    GXColor c = sLuzCuerda->en(pos, normal, {255, 255, 255, color.a});
    const GXColor map = mitad("LmBGMulti", normal);
    c.r = por(c.r, map.r), c.g = por(c.g, map.g), c.b = por(c.b, map.b);
    if (dScGame_c::currentSpawnInfo.getTrial() == SpawnInfo::TRIAL) { // El Reino Silencioso cambia los colores de sitio
        if (!dTgSiren_c::isOutOfTime()) {
            c.b = c.g;
        } else {
            c.b = c.r, c.r = c.g;
        }
    }
    return c;
}

// Como los personajes: un color en la sombra, otro en la luz, y el brillo del borde.
void dBlineMat2_c::setupGX(bool bTransparent) {
    const native::Image *image = imagen(mpTex);
    sSurface = image && escena() ? superficie(sPielLook, sSolida, image, {0, 0, 0, 0}, true) : nullptr;
}

GXColor dBlineMat2_c::shade(const Luz &light, const mVec3_c &pos, const mVec3_c &normal, GXColor color) const {
    const GXColor skin = mitad("LmChaSkin", normal), rim = mitad("LmChaAdd", normal), lit = light.suma(pos, normal);
    GXColor c;
    c.r = mSkinColor.r + (mBaseColor.r - mSkinColor.r) * skin.r / 255;
    c.g = mSkinColor.g + (mBaseColor.g - mSkinColor.g) * skin.g / 255;
    c.b = mSkinColor.b + (mBaseColor.b - mSkinColor.b) * skin.b / 255;
    const int more = (lit.r + lit.g + lit.b + por(mAddColor.r, 255 - rim.r) + por(mAddColor.g, 255 - rim.g) +
                      por(mAddColor.b, 255 - rim.b) + (rim.r + rim.g + rim.b) / 2) / 3;
    c.a = more < 255 ? more : 255;
    return c;
}

static const mColor sColor0(0x80, 0x90, 0xA0, 0xFF);
static const mColor sColor1(0x68, 0x90, 0xB8, 0xFF);
static const mColor sColor2(0x50, 0x90, 0xD0, 0xFF);
static const mColor sColor3(0x48, 0x48, 0x48, 0xFF);
static const mColor sColor4(0x54, 0x48, 0x40, 0xFF);
static const mColor sColor5(0x28, 0x48, 0x68, 0xFF);

dMdlCapTextureMgr_c *dMdlCapTextureMgr_c::sInstance;

// NONMATCHING - constructor de TList con offset distinto de 0 (el original calcula dos veces la direccion)
dMdlCapTextureMgr_c::dMdlCapTextureMgr_c() {
    sInstance = this;
}

void dMdlCapTextureMgr_c::create() {
    new dMdlCapTextureMgr_c();
}

void dMdlCapTextureMgr_c::remove() {
    if (sInstance != nullptr) {
        delete sInstance;
        sInstance = nullptr;
    }
}

void dMdlCapTextureMgr_c::draw() {
    if (mList.mCount == 0) {
        return;
    }
    static const dMdlCapTexture_c::Pass sPasses[][dMdlCapTexture_c::NUM_PASSES] = {
        {{sColor0, 0.3333f, 2.0f}, {sColor1, 0.3333f, 4.0f}, {sColor2, 0.3333f, 8.0f}},
        {{sColor3, 0.375f, 2.0f},    {sColor4, 0.6f, 4.0f},    {sColor5, 0.7f, 8.0f}},
    };
    for (CapList::Iterator it = mList.GetBeginIter(); it != mList.GetEndIter(); ++it) {
        it->draw(sPasses[it->mType]);
    }
}

void dMdlCapTextureMgr_c::append(dMdlCapTexture_c *texture) {
    mList.append(texture);
}

void dMdlCapTextureMgr_c::remove(dMdlCapTexture_c *texture) {
    mList.removeIfLinked(texture);
}

s32 GetTexSize() {
    return 256;
}

s32 dMdlCapTexture_c::getNumPasses() {
    return NUM_PASSES;
}

dMdlCapTexture_c::dMdlCapTexture_c(s32 type)
    : mpTexels(nullptr), mpPixels(nullptr), mIntensity(1.0f), mTevColor(0xFFFFFFFF),
      mBaseColor(0xFFFFFFFF), mType(type) {
    port::imagen::vacia(mImage);
}

dMdlCapTexture_c::~dMdlCapTexture_c() {
    delete[] mpTexels;
    delete[] mpPixels;
    mpTexels = nullptr;
    mpPixels = nullptr;
}

static constexpr int kSideLog2 = 6, kSide = 1 << kSideLog2, kTexels = kSide * kSide;
static constexpr int kBall = 32;           // La bola de luz, por filas desde la de arriba
static constexpr u16 kNobody = 0xFFFF; // Ningún triángulo pasa por ahí

struct Corner {
    f32 s, t; // En puntos de la imagen
    f32 x, y; // En puntos de la bola
};

// Los puntos cuyo centro cae en el triángulo.
static void fillTriangle(u16 *texels, const Corner (&c)[3]) {
    using nw4r::ut::Clamp;
    using nw4r::ut::Max;
    using nw4r::ut::Min;
    const f32 as = c[1].s - c[0].s, at = c[1].t - c[0].t, bs = c[2].s - c[0].s, bt = c[2].t - c[0].t;
    const f32 area = as * bt - bs * at;
    const int s0 = int(__builtin_floorf(Min(Min(c[0].s, c[1].s), c[2].s))), s1 = int(Max(Max(c[0].s, c[1].s), c[2].s));
    const int t0 = int(__builtin_floorf(Min(Min(c[0].t, c[1].t), c[2].t))), t1 = int(Max(Max(c[0].t, c[1].t), c[2].t));
    if (__builtin_fabsf(area) < 1e-3f || s1 - s0 > kSide || t1 - t0 > kSide) {
        return;
    }
    for (int y = t0; y <= t1; y++) {
        for (int x = s0; x <= s1; x++) {
            const f32 ps = x + 0.5f - c[0].s, pt = y + 0.5f - c[0].t;
            f32 w[3];
            w[1] = (ps * bt - bs * pt) / area;
            w[2] = (as * pt - ps * at) / area;
            w[0] = 1.0f - w[1] - w[2];
            if (w[0] < 0.0f || w[1] < 0.0f || w[2] < 0.0f) {
                continue;
            }
            const int bx = int(w[0] * c[0].x + w[1] * c[1].x + w[2] * c[2].x), by = int(w[0] * c[0].y + w[1] * c[1].y + w[2] * c[2].y);
            // La primera fila de la memoria es la de abajo
            texels[native::texelIndex(x & (kSide - 1), ~y & (kSide - 1), kSide)] = Clamp(by, 0, kBall - 1) * kBall + Clamp(bx, 0, kBall - 1);
        }
    }
}

// Los triángulos de una forma, puestos en la imagen por la coordenada con la que su material la mira.
static void fillShape(u16 *texels, const nw4r::g3d::ResShp &shp, int coordinate) {
    struct Label {
        u32 magic, number;
        s32 model;
    }; // port/modelo.hpp
    const Label &label = reinterpret_cast<const Label &>(shp.ref().tagPrimDL);
    const u8 *base = reinterpret_cast<const u8 *>(&label) + label.model;
    const native::Model &m = *reinterpret_cast<const native::Model *>(base);
    const native::Shape &shape = reinterpret_cast<const native::Shape *>(base + m.shapes)[label.number];
    const u16 want = coordinate ? native::ShapeTexture1 : native::ShapeTexture0;
    if (!(shape.flags & native::ShapeNormal) || !(shape.flags & want)) {
        return;
    }
    const bool floats = shape.flags & (coordinate ? native::ShapeTexture1Float : native::ShapeTexture0Float);
    int at = 20; // Sitio (3 floats), normal y matriz (4 shorts)
    if (coordinate && shape.flags & native::ShapeTexture0) {
        at += shape.flags & native::ShapeTexture0Float ? 8 : 4;
    }
    const native::Group *groups = reinterpret_cast<const native::Group *>(base + m.groups) + shape.firstGroup;
    const u16 *indices = reinterpret_cast<const u16 *>(base + shape.indices);
    for (int g = 0; g < shape.groupCount; g++) {
        for (u32 i = 0; i + 2 < groups[g].indexCount; i += 3) {
            Corner c[3];
            for (int k = 0; k < 3; k++) {
                const u8 *v = base + shape.vertices + indices[groups[g].firstIndex + i + k] * shape.stride;
                const s16 *n = reinterpret_cast<const s16 *>(v + 12);
                const f32 half = 0.5f * kBall / (std::hypot(f32(n[0]), f32(n[1]), f32(n[2])) + 1e-3f);
                c[k].x = 0.5f * kBall + n[0] * half, c[k].y = 0.5f * kBall - n[1] * half;
                const f32 step = shape.textureStep[coordinate] * kSide;
                c[k].s = floats ? reinterpret_cast<const f32 *>(v + at)[0] * kSide : reinterpret_cast<const s16 *>(v + at)[0] * step;
                c[k].t = floats ? reinterpret_cast<const f32 *>(v + at)[1] * kSide : reinterpret_cast<const s16 *>(v + at)[1] * step;
            }
            fillTriangle(texels, c);
        }
    }
}

// Con qué coordenada de los vértices mira este material la imagen de la piel; menos de 0: no la lleva.
static int skinCoordinate(const nw4r::g3d::ResMat &mat) {
    const auto &look = reinterpret_cast<const port::modelo::Aspecto &>(mat.GetResTev().ref().dl);
    if (!port::modelo::es(look)) {
        return -1;
    }
    for (u16 i = 0; i < mat.GetNumResTexPlttInfo(); i++) {
        const nw4r::g3d::ResTexPlttInfo info = mat.GetResTexPlttInfo(i);
        if (std::strcmp(info.GetTexName(), "SSS")) {
            continue;
        }
        for (int unit = 0; unit < 3; unit++) {
            if (look.look.unit[unit] == native::U_Material + info.ref().mapID) {
                const native::Generator from = look.look.coordinate[unit].generator;
                return from == native::Generator::Texture0 ? 0 : from == native::Generator::Texture1 ? 1 : -1;
            }
        }
    }
    return -1;
}

static void fillModel(u16 *texels, const nw4r::g3d::ResMdl &mdl) {
    namespace ResByteCodeData = nw4r::g3d::ResByteCodeData;
    std::fill_n(texels, kTexels, kNobody);
    for (const char *name : {"DrawOpa", "DrawXlu"}) {
        const u8 *code = mdl.GetResByteCode(name);
        for (; code != nullptr && *code != ResByteCodeData::END; code += sizeof(ResByteCodeData::DrawParams)) {
            const auto &d = *reinterpret_cast<const ResByteCodeData::DrawParams *>(code);
            const nw4r::g3d::ResShp shp = mdl.GetResShp(d.shpIdHi << 8 | d.shpIdLo);
            const int coordinate = skinCoordinate(mdl.GetResMat(d.matIdHi << 8 | d.matIdLo));
            if (coordinate >= 0 && port::dibujo::es(shp)) {
                fillShape(texels, shp, coordinate);
            }
        }
    }
    // Un borde alrededor de cada pieza, para que el filtro no traiga lo que hay fuera
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < kSide; y++) {
            for (int x = 0; x < kSide; x++) {
                u16 &d = texels[native::texelIndex(x, y, kSide)];
                static const s8 sAround[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (int k = 0; k < 4 && d == kNobody; k++) {
                    d = texels[native::texelIndex((x + sAround[k][0]) & (kSide - 1), (y + sAround[k][1]) & (kSide - 1), kSide)];
                }
            }
        }
    }
    std::replace(texels, texels + kTexels, kNobody, u16((kBall / 2) * kBall + kBall / 2));
}

bool dMdlCapTexture_c::create(
    m3d::smdl_c *, u16, u16, f32, f32 intensity, EGG::Heap *heap, m3d::bmdl_c *target
) {
    mpTexels = new (heap, 4) u16[kTexels];
    mpPixels = new (heap, native::kGpuAlign) u32[kTexels];
    if (mpTexels == nullptr || mpPixels == nullptr) {
        return false;
    }
    mIntensity = intensity;
    fillModel(mpTexels, target->getResMdl());
    std::memset(mpPixels, 0xFF, kTexels * sizeof(u32));
    DCStoreRange(mpPixels, kTexels * sizeof(u32));

    native::Image &image = port::imagen::de(mImage);
    port::imagen::vacia(image);
    image.format = native::PixelFormat::RGBA8;
    image.width = image.height = kSide;
    image.widthLog2 = image.heightLog2 = kSideLog2;
    image.wrapS = image.wrapT = 1;
    image.dataSize = kTexels * sizeof(u32);
    image.minFilter = image.magFilter = image.levels = 1;
    port::imagen::pixeles(image, mpPixels);
    return true;
}

void dMdlCapTexture_c::draw(const Pass *passes) {
    if (mpPixels == nullptr) {
        return;
    }
    int side;
    const u8(*ball)[4] = port::efecto::bola("LmChaSkin", side);
    if (ball == nullptr || side > kBall) {
        return;
    }

    // La bola, ya con los colores de la piel y la suma de las tres copias teñidas
    u32 lut[3][256];
    const u8 shadow[3] = {mBaseColor.r, mBaseColor.g, mBaseColor.b}, light[3] = {mTevColor.r, mTevColor.g, mTevColor.b};
    for (int k = 0; k < 3; k++) {
        f32 tint[NUM_PASSES];
        for (int i = 0; i < NUM_PASSES; i++) {
            const GXColor &c = passes[i].mTint;
            tint[i] = (k == 0 ? c.r : k == 1 ? c.g : c.b) * nw4r::ut::Min(mIntensity * passes[i].mIntensity, 1.0f) * 2.0f / 255.0f;
        }
        for (int v = 0; v < 256; v++) {
            const f32 lit = nw4r::ut::Min(2.0f * (shadow[k] + (light[k] - shadow[k]) * v / 255.0f), 255.0f);
            f32 sum = 0.0f;
            for (int i = 0; i < NUM_PASSES; i++) {
                sum += nw4r::ut::Min(lit * tint[i], 255.0f) * (1.0f - sum / 255.0f); // Cada copia llena lo que le falta a la otra
            }
            lut[k][v] = u32(sum + 0.5f) << (24 - 8 * k);
        }
    }
    static u32 sLit[kBall * kBall];
    for (int y = 0; y < kBall; y++) {
        for (int x = 0; x < kBall; x++) {
            const u8 *p = ball[y * side / kBall * side + x * side / kBall];
            sLit[y * kBall + x] = lut[0][p[0]] | lut[1][p[1]] | lut[2][p[2]] | 0xFF;
        }
    }
    for (int i = 0; i < kTexels; i++) {
        mpPixels[i] = sLit[mpTexels[i]];
    }
    DCStoreRange(mpPixels, kTexels * sizeof(u32));
}
