// The far looks painted: every dot takes the lightest of the ones around it, more and more from one distance to another.
// The original finds the depth of each pixel in an image; here two planes at the depths of a quarter and three quarters of
// the way cover what lies behind them. What it sharpens afterwards is gone again at 400 x 240.
namespace port { unsigned gBrillaTodo = ~0u; } // The last step this was drawn in: from then on everything shines the same (eggDrawPathBloom.cpp)
namespace {
using namespace render::hand;
constexpr native::Look kLightest = keeping(look({{subtract(Image1, Image0), keep(Raster)}, {add(Before, Image0), keep(Before)}, {subtract(Image2, Before), keep(Before)}, {add(Before, Kept), keep(Before)}}), 1);
constexpr native::PixelState kBehind = pixels(Over, DepthTested);
} // namespace

void dPostEffectKernel_c::draw(f32, f32) {}
void dScreenEffectFog_c::calcDepthTexture() {}

void dScreenEffectFog_c::internalDraw(u16 idx) {
    if (idx != 0) {
        return;
    }
    port::gBrillaTodo = render::step();
    const f32 far = EGG::GlobalDrawState::getScreen().GetFarZ();
    if ((mFlags & FLAG_DARKEN) != 0 || mBlurDist + 0.25f * mBlurDiffuse >= far || !port::efecto::escena()) {
        return;
    }
    static const native::Image sPicture = [] { native::Image i; port::imagen::cuadro(i, render::Copy::Sharp, 608, 456); return i; }();
    render::copyPicture(render::Copy::Sharp, 0, 0, 400, 240);

    static const f32 sAround[3][2] = {{0.0f, -1.6f}, {-1.4f, 0.8f}, {1.4f, 0.8f}}; // Its two rounds of three dots reach this far
    render::Surface surface = render::hand::surface(kLightest, kBehind);
    for (int i = 0; i < 3; i++) {
        render::Matrix *m = render::keep<render::Matrix>();
        if (m == nullptr) {
            return;
        }
        *m = {{{1, 0, 0, sAround[i][0] * mKernels[0].mRadius / 608}, {0, 1, 0, sAround[i][1] * mKernels[0].mRadius / 456}, {0, 0, 1, 0}}};
        surface.image[i] = &sPicture;
        surface.texture[i] = m;
    }
    const render::Surface *s = render::keepSurface(surface);
    // Medio punto más: el filtro mezcla los dos que tiene al lado
    const f32 right = 1.4f * mKernels[0].mRadius / 608 + 0.5f / 400, up = 1.6f * mKernels[0].mRadius / 456 + 0.5f / 240;
    port::efecto::plano(s, mBlurDist + 0.25f * mBlurDiffuse, {0xFF, 0xFF, 0xFF, 0x80}, right, up);
    if (mBlurDist + 0.75f * mBlurDiffuse < far) {
        port::efecto::plano(s, mBlurDist + 0.75f * mBlurDiffuse, {0xFF, 0xFF, 0xFF, 0xFF}, right, up);
    }
}
