// What shines: whatever is brighter than a threshold shines a little more, in the colour of the place. Most of the game's
// warm light is this.
//
// The original keeps, of a copy of a quarter of the size, the colour times how much brighter it is; adds it up from eight
// dots around each one, and once more from a copy half as big; and lays both on top, each with its strength. The sums are
// so large that nearly all that shines is full, and the strengths are what is seen. Here the PICA does it all in one quad
// on a copy of half the size: the mean of two dots, the threshold, the first sum, and for the second how much it shines
// without its colour, which fills much sooner. The wide halos of some cinematics take three quads: with two dots so far
// apart, what is seen is two ghosts.
//
// The picture's alpha says what shines, but the soft far (unk_screen_effect.inc) and nearly every material leave the same
// value in it, so it only counts in places without the soft far, where what does not move does not shine.
#include "egg/gfx/eggDrawPathBloom.h"
#include "egg/gfx/eggDrawGX.h"
#include "egg/math/eggInterpolate.h"

#include "port/efecto.hpp"
#include "port/imagen.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace port { extern unsigned gBrillaTodo; } // unk_screen_effect.inc: el paso en que ha puesto la misma alfa en todas partes

namespace EGG {
namespace {

using namespace render::hand;

// Weights of red, green and blue in how bright a colour is, as the PICA's dot product takes them: 4 (a - 1/2) (b - 1/2)
// summed. With these it is 1.718 (brightness - 1/2): twice the difference in the Wii's grey, which runs from 16 to 235.
constexpr f32 kPesos[3]{32, 64, 12};
constexpr Half punto(Arg a, Arg b, std::uint8_t scale) { return {7, a, b, b, scale}; } // Into the alpha too
constexpr Constant kHalf = all(native::P_Eighth + 4);

constexpr native::Look kLuz = keeping(look({
    {mix(Image0, Image1, Fixed), keep(Fixed), kHalf},
    {addSigned(Before, Fixed), keep(Fixed), K0},                         // The threshold falls on 1/2
    {punto(Before, Fixed, 0), punto(Before, Fixed, 2), K1},              // By how much it is above it
    {fourfold(times(Before, Kept)), fourfold(times(Before, Fixed)), K3}, // The first sum; the second, without colour
    {mix(alphaOf(Before), Before, Fixed), keep(Before), K3},             // How much of each
    {times(Before, Fixed), keep(Before), K2}}), 0);
constexpr Blend kSuma{native::Factor::One, native::Factor::One};
constexpr Blend kHastaBlanco{native::Factor::OneMinusDestination, native::Factor::One}; // Never past white
constexpr Blend kSoloMarcado{native::Factor::DestinationAlpha, native::Factor::One};

} // namespace

DrawPathBloom::DrawPathBloom() : field_0x01C(1), mData(BinData()) {
    mData.mThreshold = 0.5f;
    mData.mThresholdColor = DrawGX::WHITE;
    mData.mColor = DrawGX::WHITE;
    mData.mFlags = FLAG_THIRD_PASS | FLAG_USE_Z24;

    mData.mBlurParam0.mRadius = 1.0f;
    mData.mBlurParam0.mIntensity = 0.3f;
    mData.mBlurParam0.mCopyFilter = 0x15;

    mData.mBlurParam1.mRadius = 2.0f;
    mData.mBlurParam1.mIntensity = 0.08f;
    mData.mBlurParam1.mCopyFilter = 0x15;

    mData.mBlurParam2.mRadius = 4.0f;
    mData.mBlurParam2.mIntensity = 0.04f;
    mData.mBlurParam2.mCopyFilter = 0x15;

    mData.mNumStages = 2;
    mData.mBlendType = 1;

    mData.field_0x90 = 0.0f;
    mData.field_0x8C = 0.0f;

    mData.mCopyFilter = 0x15;
}

DrawPathBloom::~DrawPathBloom() {}

void DrawPathBloom::internalResetForDraw() {}

void DrawPathBloom::internalDraw(u16 idx) {
    if (idx != 2 || mData.mBlendType == 5) return;
    const BlurParam &cerca = mData.mBlurParam0, &lejos = mData.mBlurParam1;
    const f32 primera = std::max(mData.field_0x8C, 0.0f);
    f32 segunda = (mData.mFlags & FLAG_THIRD_PASS) != 0 ? std::max(mData.field_0x90, 0.0f) : 0.0f;
    // The second sum is that of 16 dots of the first one: if they do not fill it, it is the first one again, only weaker
    const f32 otraVez = 16.0f * lejos.mIntensity;
    if (otraVez <= 1.0f) segunda *= otraVez;
    // Some palettes of the cinematics soften it once more, with the alpha of the colour
    const f32 suave = mData.mBlendType == 2 ? mData.mColor.a / 255.0f : 1.0f;
    const f32 fuerza = (primera + segunda) * suave;
    if (fuerza < 1.0f / 255.0f || !port::efecto::pantalla()) return;

    static const native::Image sCuadro = [] { native::Image i; port::imagen::cuadro(i, render::Copy::Soft, 608, 456); return i; }();
    render::copyPicture(render::Copy::Soft, 0, 0, 400, 240);
    render::Surface s = surface(kLuz, pixels(port::gBrillaTodo != render::step() ? kSoloMarcado : mData.mBlendType == 1 ? kHastaBlanco : kSuma, NoDepth));
    // In dots of a quarter of the size; what such a small copy softens on its own counts as half a dot
    const f32 ancho = (primera * cerca.mRadius + segunda * std::hypot(cerca.mRadius, 2.0f * lejos.mRadius)) / (primera + segunda);
    const u32 veces = ancho > 1.3f ? 3 : 1;
    const auto octeto = [](f32 v) { return u8(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    std::fill_n(s.colors.konst[0], 4, octeto(1.0f - mData.mThreshold));
    std::fill_n(s.colors.konst[3], 3, octeto(otraVez <= 1.0f ? 1.0f : primera / (primera + segunda)));
    s.colors.konst[3][3] = octeto(2.0f * lejos.mIntensity);
    const u8 color[3] = {mData.mColor.r, mData.mColor.g, mData.mColor.b};
    for (u32 i = 0; i < 3; i++) {
        s.colors.konst[1][i] = u8(128.0f + kPesos[i] * std::clamp(cerca.mIntensity, 0.0f, 1.0f) + 0.5f);
        s.colors.konst[2][i] = octeto(color[i] / 255.0f * fuerza / veces);
    }
    s.image[0] = s.image[1] = &sCuadro;
    for (u32 vez = 0; vez < veces; vez++) {
        // Two dots facing each other; from one quad to the next they turn a third of the way and move out
        const f32 radio = veces == 1 ? cerca.mRadius : ancho * (0.7f + 0.3f * vez), lado = std::hypot(radio, 0.5f);
        const f32 giro = std::numbers::pi_v<f32> * (0.25f + vez / 3.0f), x = lado * std::cos(giro) / 152, y = lado * std::sin(giro) / 114;
        for (u32 i = 0; i < 2; i++) {
            render::Matrix *m = render::keep<render::Matrix>();
            if (m == nullptr) return;
            *m = {{{1, 0, 0, i == 0 ? x : -x}, {0, 1, 0, i == 0 ? y : -y}, {0, 0, 1, 0}}};
            s.texture[i] = m;
        }
        const render::Surface *luz = render::keepSurface(s);
        port::efecto::aTrozos(std::abs(x), std::abs(y), [&](f32 x0, f32 y0, f32 x1, f32 y1, f32 s0, f32 t0, f32 s1, f32 t1) {
            port::efecto::rectangulo(luz, DrawGX::WHITE, x0, y0, x1, y1, s0, t0, s1, t1);
        });
    }
}

void DrawPathBloom::SetBinaryInner(const Bin &bin) {
    switch (bin.mHeader.mVersion) {
        case 0: {
            mData = bin.mData;
            mData.mFlags |= FLAG_USE_Z24;
            mData.mBlurParam0.mCopyFilter = 0x15;
            mData.mBlurParam2.mCopyFilter = 0x15;
            mData.mBlurParam1.mCopyFilter = 0x15;
            mData.field_0x90 = 0.0f;
            mData.field_0x8C = 0.0f;
            mData.mCopyFilter = 0x15;
            break;
        }
        case 1: {
            mData = bin.mData;
            mData.mFlags |= FLAG_USE_Z24;
            mData.mBlurParam0.mCopyFilter = 0x15;
            mData.mBlurParam2.mCopyFilter = 0x15;
            mData.mBlurParam1.mCopyFilter = 0x15;
            mData.mCopyFilter = 0x15;
            break;
        }
        case 2: {
            mData = bin.mData;
            mData.mFlags |= FLAG_USE_Z24;
            break;
        }
    }
}

void DrawPathBloom::GetBinaryInner(Bin *pBin) const {
    pBin->mData = mData;
}

void DrawPathBloom::SetBinaryInner(const Bin &bin1, const Bin &bin2, f32 blend) {
    Bin bin;
    bin.mHeader = bin1.mHeader;
    bin.mData.mFlags = bin1.mData.mFlags;
    bin.mData.field_0x0E = bin1.mData.field_0x0E;
    bin.mData.mBlendType = bin1.mData.mBlendType;
    bin.mData.mNumStages = bin1.mData.mNumStages;
    bin.mData.mThreshold = blendValue(bin1.mData.mThreshold, bin2.mData.mThreshold, blend);
    bin.mData.mThresholdColor = blendColor(bin1.mData.mThresholdColor, bin2.mData.mThresholdColor, blend);
    bin.mData.mColor = blendColor(bin1.mData.mColor, bin2.mData.mColor, blend);
    bin.mData.mBlurParam0.mRadius =
        blendValue(bin1.mData.mBlurParam0.mRadius, bin2.mData.mBlurParam0.mRadius, blend);
    bin.mData.mBlurParam0.mIntensity =
        blendValue(bin1.mData.mBlurParam0.mIntensity, bin2.mData.mBlurParam0.mIntensity, blend);
    bin.mData.mBlurParam0.mCopyFilter =
        blendValue(bin1.mData.mBlurParam0.mCopyFilter, bin2.mData.mBlurParam0.mCopyFilter, blend);
    bin.mData.mBlurParam1.mRadius =
        blendValue(bin1.mData.mBlurParam1.mRadius, bin2.mData.mBlurParam1.mRadius, blend);
    bin.mData.mBlurParam1.mIntensity =
        blendValue(bin1.mData.mBlurParam1.mIntensity, bin2.mData.mBlurParam1.mIntensity, blend);
    bin.mData.mBlurParam1.mCopyFilter =
        blendValue(bin1.mData.mBlurParam1.mCopyFilter, bin2.mData.mBlurParam1.mCopyFilter, blend);
    bin.mData.mBlurParam2.mRadius =
        blendValue(bin1.mData.mBlurParam2.mRadius, bin2.mData.mBlurParam2.mRadius, blend);
    bin.mData.mBlurParam2.mIntensity =
        blendValue(bin1.mData.mBlurParam2.mIntensity, bin2.mData.mBlurParam2.mIntensity, blend);
    bin.mData.mBlurParam2.mCopyFilter =
        blendValue(bin1.mData.mBlurParam2.mCopyFilter, bin2.mData.mBlurParam2.mCopyFilter, blend);
    bin.mData.field_0x8C = blendValue(bin1.mData.field_0x8C, bin2.mData.field_0x8C, blend);
    bin.mData.field_0x90 = blendValue(bin1.mData.field_0x90, bin2.mData.field_0x90, blend);
    bin.mData.mCopyFilter = blendValue(bin1.mData.mCopyFilter, bin2.mData.mCopyFilter, blend);
    SetBinaryInner(bin);
}

} // namespace EGG
