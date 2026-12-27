// What is out of focus, behind the point the scene looks at or in front of it: the picture at half its size, softened, on
// planes at the depths where the blur sets in. Whatever lies beyond a plane (or before it) is covered by it. The original
// makes a mask from the depth of every pixel instead; the PICA cannot read that depth so cheaply.
namespace {
using namespace render::hand;
constexpr Constant kThird = all(native::P_Eighth + 3);
constexpr native::Look kSoft = look({{mix(Image0, Image1, Fixed), keep(Raster), all(native::P_Eighth + 4)}, {mix(Before, Image2, Fixed), keep(Before), kThird}});
constexpr native::Look kSofter = look({{keep(Image0), keep(Raster)}});
constexpr native::PixelState kBehind = pixels(Over, DepthTested), kBefore = pixels(Over, Depth{FartherOrSame, false});
} // namespace

DrawPathDOF::DrawPathDOF()
    : field_0x1C(1), mBlurAlpha{0xFF, 0xFF}, field_0x20(1), field_0x24(30.0f), field_0x28(20.0f), field_0x2C(20.0f), field_0x30(1.6f),
      field_0x34(0), field_0x38(2), field_0x5C(0.0f), field_0x60(0.0f), field_0x64(0.4f), field_0x68(0.2f), field_0x6C(-0.0075f),
      field_0x70(-0.0075f), field_0x74(10.0f), field_0x78(15.0f), field_0x7C(1.0f), field_0x80(21), mpBlur(nullptr), mpMaskDof(nullptr),
      mpTextureBuffer(nullptr), mpMask(nullptr) {}
DrawPathDOF::~DrawPathDOF() {}
void DrawPathDOF::internalResetForDraw() {}

void DrawPathDOF::internalDraw(u16 idx) {
    static const int sSamples[] = {4, 2, 1, 0};
    if (idx != 2 || field_0x34 < 0 || field_0x34 > 3 || sSamples[field_0x34] == 0 || (mBlurAlpha[0] | mBlurAlpha[1]) == 0 || !port::efecto::escena()) {
        return;
    }
    static const native::Image sPicture = [] { native::Image i; port::imagen::cuadro(i, render::Copy::Soft, 608, 456); return i; }();
    render::copyPicture(render::Copy::Soft, 0, 0, 400, 240);

    // The radius counts in dots of the original's half-size picture
    const f32 radius = field_0x34 != 2 ? field_0x30 : 0.0f;
    static const f32 sAround[3][2] = {{0.0f, 1.0f}, {0.866f, -0.5f}, {-0.866f, -0.5f}};
    render::Surface surface = render::hand::surface(kSoft, kBehind);
    for (int i = 0; i < 3; i++) {
        render::Matrix *m = render::keep<render::Matrix>();
        if (m == nullptr) {
            return;
        }
        *m = {{{1, 0, 0, sAround[i][0] * radius / 320}, {0, 1, 0, sAround[i][1] * radius / 228}, {0, 0, 1, 0}}};
        surface.image[i] = &sPicture;
        surface.texture[i] = m;
    }

    const Screen &screen = GlobalDrawState::getScreen();
    for (int side = 0; side < 2; side++) { // In front, then behind
        if (mBlurAlpha[side] == 0) {
            continue;
        }
        surface.pixel = side == 0 ? kBefore : kBehind;
        // The blur grows with the distance from the focus to the end of the range: evenly, squared or to the fourth
        f32 before = 0.0f;
        for (int step = 0; step < 2; step++) {
            const f32 way = step == 0 ? 0.75f : 1.0f;
            const f32 depth = field_0x24 + (side == 0 ? -0.5f : 0.5f) * way * field_0x28;
            if (depth <= screen.GetNearZ() * 1.01f || depth >= screen.GetFarZ()) {
                continue;
            }
            f32 strength = way;
            for (int i = 0; i < field_0x38; i++) {
                strength *= strength;
            }
            strength *= mBlurAlpha[side] / 255.0f;
            const f32 alpha = (strength - before) / (1.0f - before + 1e-6f); // Over what the plane before has laid
            before = strength;
            surface.look = step == 0 ? &kSofter : &kSoft;
            port::efecto::plano(render::keepSurface(surface), depth, {0xFF, 0xFF, 0xFF, u8(alpha * 255.0f + 0.5f)}, 0.866f * radius / 320, 0.5f * radius / 228);
        }
    }
}
