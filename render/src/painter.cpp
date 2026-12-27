#include "painter.hpp"
#include "matrix.hpp"
#include "render/hand.hpp"

#include <algorithm>
#include <cmath>
#include <array>
#include <cmath>
#include <cstdio>

namespace render {
namespace {
#include "scene_paths.inc"

using namespace native;

// Constants of the vertex program (scene.v.pica).
enum Row : unsigned {
    R_Palette = 0, R_Projection = 60, R_Texture = 64, R_Fog = 73, R_Low, R_Slope, R_MaterialFixed, R_MaterialVertex, R_Ambient,
    R_LightPlace0, R_LightColor0, R_LightPlace1, R_LightColor1, R_Pick, R_Movement = R_Pick + 4
};
enum Switch : u32 { S_Lit = 1, S_SecondLight = 2, S_Picks = 4, S_FogInAlpha = 8, S_Normals = 16, S_Stretched = 32, S_Unit0 = 64 };
enum HandSwitch : u32 { H_Behind = 1, H_More = 2 }; // Of hand.v.pica

unsigned gCrooked;                   // Images left out
volatile bool gBlendLevels;          // For comparisons
constexpr u32 kVideoMemory = 0x18000000; // Vertex and index places count from here
constexpr std::size_t kSurfaceRoom = 352, kGroupRoom = 4 * 3 * kGroupMatrices + 64; // Words, more than any needs

constexpr auto kShare = [] {         // n / 255
    std::array<float, 256> t{};
    for (unsigned i = 0; i < 256; ++i) t[i] = float(i) / 255.f;
    return t;
}();
constexpr u32 word(const std::uint8_t* c) { return u32(c[0]) | u32(c[1]) << 8 | u32(c[2]) << 16 | u32(c[3]) << 24; }

// A stage that hands on what the stage before it made.
constexpr u32 kIdle[5]{0x000F000F, 0, 0, 0xFFFFFFFF, 0};

// Lets a stage read the red of a grey image where the look asks for the image's alpha: a grey image has no alpha of
// its own here, on the disc the two are the same.
u32 greyOperand(u32 source, u32 operand, unsigned greyUnits) {
    for (unsigned k = 0; k < 3; ++k) {
        const u32 color = source >> 4 * k & 15, alpha = source >> (16 + 4 * k) & 15;
        if (color >= 3 && color <= 5 && greyUnits >> (color - 3) & 1) {
            const u32 o = operand >> 4 * k & 15;
            if (o == 2 || o == 3) operand += 2u << 4 * k;                  // Alpha to red
        }
        if (alpha >= 3 && alpha <= 5 && greyUnits >> (alpha - 3) & 1) {
            const u32 o = operand >> (12 + 4 * k) & 15;
            if (o < 2) operand += 2u << (12 + 4 * k);
        }
    }
    return operand;
}

// Whether a matrix changes the angles between directions, so that normals need the matrix of its cofactors. Within
// half a degree the two agree.
bool uneven(const Matrix& a) {
    const auto& m = a.m;
    const auto dot = [&](int i, int j) { return m[0][i] * m[0][j] + m[1][i] * m[1][j] + m[2][i] * m[2][j]; };
    const float x = dot(0, 0), y = dot(1, 1), z = dot(2, 2);
    const float most = std::max(x, std::max(y, z)), least = std::min(x, std::min(y, z));
    const float slack = 0.01f * most;
    return most > 1.02f * least || std::fabs(dot(0, 1)) > slack || std::fabs(dot(1, 2)) > slack || std::fabs(dot(0, 2)) > slack;
}

// Turns a matrix in front of the eye so that its shape faces the eye (kind 1) or turns about its own y axis to it (2).
void faceEye(unsigned kind, Matrix& a) {
    auto& m = a.m;
    float size[3];
    for (int c = 0; c < 3; ++c) size[c] = std::sqrt(m[0][c] * m[0][c] + m[1][c] * m[1][c] + m[2][c] * m[2][c]);
    float y[3]{0, 1, 0}, z[3]{0, 0, 1};
    if (kind == 2 && size[1] > 0) {
        for (int r = 0; r < 3; ++r) y[r] = m[r][1] / size[1];
        const float l = std::sqrt(y[1] * y[1] + y[2] * y[2]); // z is x cross y
        z[0] = 0, z[1] = l > 0 ? -y[2] / l : 0, z[2] = l > 0 ? y[1] / l : 1;
    }
    for (int r = 0; r < 3; ++r) m[r][0] = r ? 0 : size[0], m[r][1] = y[r] * size[1], m[r][2] = z[r] * size[2];
}

// Whether hand.v.pica can draw it.
bool plain(const Surface& s) {
    const Look& look = *s.look;
    if ((s.channel[0] | s.channel[1]) & ChannelLit || look.flags & LookFogInPrimary) return false;
    for (unsigned u = 0; u < 3; ++u) {
        if (look.unit[u] == U_None || look.unit[u] == U_FogRamp) continue;
        const Generator g = look.coordinate[u].generator;
        if (g == Generator::Position || g == Generator::Normal || g == Generator::Light || g == Generator::Texture2) return false;
    }
    for (unsigned c = 0; c < 4; ++c)
        if (look.select[c] != c && look.select[c] != 4 && look.low[c] != look.high[c]) return false;
    return true;
}

// A second pass can inherit lit channels even though its combiners only
// read images and constants. Check both halves, including intermediate stages.
bool readsRaster(const Look& look) {
    for (unsigned i = 0; i < look.stageCount; ++i) {
        const LookStage& stage = look.stage[i];
        for (unsigned shift : {0u, 16u}) {
            const unsigned op = stage.combiner >> shift & 15;
            const unsigned n = !op ? 1 : op == 4 || op >= 8 ? 3 : 2;
            for (unsigned j = 0; j < n; ++j)
                if (!(stage.source >> (shift + 4 * j) & 15)) return true;
        }
    }
    return !look.stageCount; // A pass-through stage can still depend on primary colour.
}

// The least the GPU has to read and write of the picture for a surface, as four bytes: read colour, write colour,
// read depth, write depth. On the console this saved up to 0.8 ms a picture.
u32 accessOf(const Surface& s) {
    const PixelState& p = s.pixel;
    const u32 color = p.depth >> 8 & 15;
    const bool changes = s.marks != Marks::None && s.marks != Marks::Where;
    const bool writes = p.depth & kWriteDepth || changes;
    const bool tests = ((p.depth & 1) && (p.depth >> 4 & 7) != u32(Compare::Always)) || s.marks != Marks::None;
    const auto reads = [](u32 equation, u32 source, u32 destination) {
        return equation >= 3 || destination || source == 4 || source == 5 || source == 8 || source == 9 || source == 14;
    };
    const u32 b = p.blend;
    const bool needs = color != 15 || !(p.operation & 0x100) || reads(b & 7, b >> 16 & 15, b >> 20 & 15) || reads(b >> 8 & 7, b >> 24 & 15, b >> 28);
    return (color ? (needs ? 15u : 0u) | 15u << 8 : 0u) | (writes || tests ? 3u << 16 : 0u) | (writes ? 3u << 24 : 0u);
}

// The marks as the PICA's stencil test: which places the shape is drawn at, and what becomes of the marks there where the
// depth test hides it and where it does not.
struct MarkWords { u32 test, operation; };
MarkWords marksOf(const Surface& s) {
    enum : u32 { Stay = 0, Zero = 1, Replace = 2, More = 3, Less = 4 };
    const auto words = [](Compare at, u32 bits, u32 value, u32 hidden, u32 seen) {
        return MarkWords{1u | u32(at) << 4 | bits << 8 | value << 16 | bits << 24, hidden << 4 | seen << 8};
    };
    const u32 bit = 1u << (s.mark & 7);
    switch (s.marks) {
    case Marks::Count: return words(Compare::Always, 255, 0, Stay, More);
    case Marks::Uncount: return words(Compare::NotEqual, 255, 0, Less, Less);
    case Marks::Set: return words(Compare::Always, bit, bit, Stay, Replace);
    case Marks::Unset: return words(Compare::Always, bit, 0, Stay, Zero);
    case Marks::Clear: return words(Compare::NotEqual, bit, 0, Zero, Zero);
    case Marks::Where: return words(Compare::NotEqual, 255, 0, Stay, Stay);
    case Marks::Number: return words(Compare::Always, 255, s.mark, Stay, Replace);
    default: return {0, 0};
    }
}

} // namespace

unsigned crookedImages() { return gCrooked; }
void blendLevels(bool on) { gBlendLevels = on; }

// Everything the PICA remembers is written at the start of every picture, so that nothing depends on the picture
// before it or on another program (the HOME menu, an applet) that had the GPU in between.
void Painter::start() {
    Words& w = *w_;
    cellX_ = -1;
    uniformMask_ = 0;
    target(device::screen());
    w.one(reg::DepthFormat, 3);      // 24 bits, and 8 of stencil
    w.one(reg::PictureBlock32, 0);
    const u32 access[4]{15, 15, 3, 3};
    w.run(reg::ColorRead, access, 4);
    access_ = 0x03030F0F;

    // Depth: 1 at the near plane, 0 at the far one.
    const u32 depthMap[2]{float24(-1), 0};
    w.one(reg::DepthMapEnable, 1);
    w.run(reg::DepthMapScale, depthMap, 2);
    const u32 tests[4]{alphaTest_ = 0x10, marks_ = 0, markOperation_ = 0, depth_ = kWriteColor | kWriteAlpha};
    w.run(reg::AlphaTest, tests, 4);
    w.one(reg::FaceCulling, cull_ = 0);
    w.one(reg::GasDepthFunction, 0, 8);
    w.one(reg::BlendColor, 0);
    w.one(reg::BlendFunction, blend_ = kNoBlend);
    w.one(reg::LogicOperation, logic_ = 0);
    w.one(reg::ColorOperation, operation_ = kBlending, 7);
    w.one(reg::FragmentShadow, 0x3C00);
    w.one(reg::EarlyDepthTest1, 0, 1);
    w.one(reg::EarlyDepthTest2, 0);
    w.one(reg::EarlyDepthFunction, 0, 1);
    w.one(reg::EarlyDepthData, 0, 7);
    w.one(reg::ClipPlane, 0);
    w.one(reg::ScissorMode, 0);
    w.one(reg::LightingEnable0, 0);
    w.one(reg::LightingEnable1, 1);
    w.one(reg::FogColor, 0);
    w.one(reg::Unit0Shadow, 1);

    w.copy(fixed_.program.data(), fixed_.program.size());

    // Vertices: always the same five attributes. What a mesh does not have comes from these fixed values.
    static constexpr u32 none[36]{};
    w.one(reg::VertexBase, kVideoMemory >> 3);
    w.run(reg::VertexBuffer0, none, 36);
    w.one(reg::VertexInput, 0xA0000000 | 4, 0xB);
    w.one(reg::AttributeCount, 4);
    const u32 order[2]{0x43210, 0};
    w.run(reg::VertexPermutation, order, 2);
    constants(0x1E);

    for (auto& s : stage_) std::fill(std::begin(s), std::end(s), kUnknown);
    for (auto& u : unit_) std::fill(std::begin(u), std::end(u), kUnknown);
    units_ = bools_ = buffer_ = bufferColor_ = format_ = entry_ = kUnknown;
    last_ = nullptr;
    motion_ = 1;                     // None that is used
    motion(0);
    w.one(reg::UnitConfig, 1u << 16, 4); // Empties the texture cache: an address can hold another image than last time
}

// What a mesh does not have: no normal and the first matrix, no coordinates, white. A bit for each slot.
void Painter::constants(u32 slots) {
    static constexpr float value[5][2]{{0, 1}, {0, 0}, {0, 1}, {0, 1}, {255, 255}}; // The first three numbers, the last
    for (unsigned n = 1; n < 5; ++n) {
        if (!(slots >> n & 1)) continue;
        const u32 x = float24(value[n][0]), a = float24(value[n][1]);
        const u32 v[3]{a << 8 | x >> 16, x << 16 | x >> 8, x << 24 | x};
        w_->one(reg::FixedIndex, n);
        w_->run(reg::FixedData, v, 3);
    }
}

void Painter::target(const device::Target& t) {
    Words& w = *w_;
    w.one(reg::PictureInvalidate, 1);
    const u32 size = 0x01000000 | u32(t.height - 1) << 12 | t.width;
    const u32 place[3]{t.depth >> 3, t.color >> 3, size};
    w.run(reg::DepthPlace, place, 3);
    w.one(reg::RenderSize, size);
    w.one(reg::ColorFormat, t.format);
}

void Painter::eye(const Eye& e) {
    const auto (*p)[4] = e.projection;
    float between[4][4];
    const bool between_ = halfway_ && cellX_ < 0;
    view_ = e.view;
    half_ = kUnit;
    moving_ = between_ && e.moves && !e.flat;
    vertexPart_ = moving_ || (between_ && e.flat) ? -0.5f / kMovementOne : 0.f;
    if (!inverse(e.view, back_)) back_ = kUnit;
    if (moving_) {
        view_ = halfwayView(e.before, e.view);
        half_ = product(view_, back_);
        if (!inverse(view_, back_)) back_ = kUnit;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) between[r][c] = (e.projection[r][c] + e.projectionBefore[r][c]) * 0.5f;
        p = between;
    }
    std::memcpy(projection_, p, sizeof projection_);
    sendProjection();
    ++stamp_;                        // What was made in front of the eye before is worth nothing now
    used_ = 0;
    last_ = nullptr;                 // Lights are measured in front of the eye
}

// Adjacent materials frequently share the projection, fog and texture transforms.
// Send one contiguous span covering the changed rows, comparing the exact bits
// we send to the GPU. The journal is reset on every picture, including after HOME.
void Painter::uniforms(unsigned first, unsigned count, const float (*values)[4]) {
    static_assert(R_Movement - R_Projection < sizeof(uniforms_) / sizeof(uniforms_[0]));
    const unsigned offset = first - R_Projection;
    unsigned start = count, end = 0;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned index = offset + i;
        const u32 bit = 1u << index;
        if ((uniformMask_ & bit) && !std::memcmp(uniforms_[index], values[i], sizeof uniforms_[index])) continue;
        uniformMask_ |= bit;
        std::memcpy(uniforms_[index], values[i], sizeof uniforms_[index]);
        start = std::min(start, i);
        end = i + 1;
    }
    if (start < end) w_->rows(first + start, end - start, values + start);
}

void Painter::sendProjection() {
    // The LCD stands on its side: its rows run up the picture, its columns from left to right.
    float turned[4][4];
    std::memcpy(turned, projection_, sizeof turned);
    if (cellX_ < 0)
        for (int c = 0; c < 4; ++c) turned[0][c] = projection_[1][c], turned[1][c] = -projection_[0][c];
    uniforms(R_Projection, 4, turned);
}

void Painter::motion(float part) {
    if (part == motion_) return;
    motion_ = part;
    const float row[1][4]{{part, 0, 0, 0}};
    uniforms(R_Movement, 1, row);
}

// Where a pose's matrix lies in this picture.
Matrix Painter::inWorld(const Pose& p, unsigned n) const {
    return moving_ && p.before ? middlePose(p.now[n], p.before[n]) : p.now[n];
}
const Matrix* Painter::inFront(const Pose& p, unsigned n, Matrix& spare, bool& odd) {
    if (p.stamp != stamp_) {
        p.stamp = stamp_;
        p.made = used_ + p.count <= kMade ? used_ : ~0u;
        if (p.made != ~0u) {
            std::memset(state_.data() + used_, 0, p.count);
            used_ += p.count;
        }
    }
    u8 none = 0;
    const bool kept = p.made != ~0u;
    Matrix& m = kept ? made_[p.made + n] : spare;
    u8& state = kept ? state_[p.made + n] : none;
    if (!state) {
        const bool between = moving_ && p.before;
        if (p.eye) m = between ? middlePose(p.now[n], p.before[n]) : moving_ ? product(half_, p.now[n]) : p.now[n];
        else m = between ? product(view_, middlePose(p.now[n], p.before[n])) : product(view_, p.now[n]);
        state = p.even && !p.even[n] && uneven(m) ? 3 : 1;
    }
    odd |= state == 3;
    return &m;
}

void Painter::clipSides() {
    // Clip boxes against the active cinema bars as well. Keep two pixels
    // for the integer viewport origin, PICA precision and edge coverage.
    auto& side = side_;
    std::fill_n(side, 4, 1.f);
    if (cellX_ < 0 && scissor_.width > 0 && scissor_.height > 0 &&
        window_[2] > 0 && window_[3] > 0) {
        const float left = scissor_.x - window_[0], top = scissor_.y - window_[1];
        const float dx = 2.f / window_[2], dy = 2.f / window_[3];
        side[0] -= std::max(0.f, left - 2) * dx;
        side[1] -= std::max(0.f, window_[2] - left - scissor_.width - 2) * dx;
        side[2] -= std::max(0.f, window_[3] - top - scissor_.height - 2) * dy;
        side[3] -= std::max(0.f, top - 2) * dy;
    }
}

void Painter::window(float x, float y, float width, float height) {
    window_[0] = x, window_[1] = y, window_[2] = width, window_[3] = height;
    clipSides();
    if (last_ && plain_) last_ = nullptr; // Its rows may hold the window
    const bool small = cellX_ >= 0;
    const float w = small ? width : height, h = small ? height : width;
    const u32 v[4]{float24(w / 2), float31(2 / w) << 1, float24(h / 2), float31(2 / h) << 1};
    w_->run(reg::ViewportWidth, v, 4);
    int left = int(device::kScreenHeight) - int(y + height), low = int(device::kScreenWidth) - int(x + width);
    if (small) left = cellX_ + int(x), low = cellY_ + int(kSilhouetteSize) - int(y + height);
    w_->one(reg::ViewportPlace, u32(low & 0x3FF) << 16 | u32(left & 0x3FF));
}

void Painter::clip(const ScissorEntry& e) {
    scissor_ = e;
    clipSides();
    if (!e.width) {                  // Only what lies outside the whole target
        const device::Target& t = cellX_ < 0 ? device::screen() : device::silhouettes();
        const u32 none[3]{1, 0, u32(t.height - 1) << 16 | (t.width - 1u)};
        w_->run(reg::ScissorMode, none, 3);
        return;
    }
    unsigned left = device::kScreenHeight - unsigned(e.y + e.height), low = device::kScreenWidth - unsigned(e.x + e.width);
    unsigned across = unsigned(e.height), up = unsigned(e.width);
    if (cellX_ >= 0) {
        left = unsigned(cellX_ + e.x), low = unsigned(cellY_ + int(kSilhouetteSize) - e.y - e.height);
        across = unsigned(e.width), up = unsigned(e.height);
    }
    const u32 words[3]{3, low << 16 | left, (low + up - 1) << 16 | (left + across - 1)};
    w_->run(reg::ScissorMode, words, 3);
}

// Goes over to one of the small images, or back to the picture. Returns the entry to go on after.
const Entry* Painter::silhouette(const SilhouetteEntry& e) {
    Words& w = *w_;
    const bool small = e.number < kSilhouettes;
    if (small && !first_) {          // They are there already
        const Entry* last = &e;
        while (last->next && !(last->kind == Kind::Silhouette && static_cast<const SilhouetteEntry*>(last)->number == kSilhouettes)) last = last->next;
        return last;
    }
    if (small && cellX_ < 0) std::copy(window_, window_ + 4, pictureWindow_), pictureScissor_ = scissor_;
    if (small != (cellX_ >= 0)) {
        w.one(reg::PictureFlush, 1);
        target(small ? device::silhouettes() : device::screen());
        if (!small) w.one(reg::UnitConfig, 1u << 16, 4); // The images changed under their address
        last_ = nullptr;
    }
    if (small) {
        cellX_ = int(e.number & 1) * int(kSilhouetteSize), cellY_ = int(e.number >> 1) * int(kSilhouetteSize);
        window(0, 0, float(kSilhouetteSize), float(kSilhouetteSize));
        ScissorEntry whole{};
        whole.width = whole.height = kSilhouetteSize;
        clip(whole);
    } else if (cellX_ >= 0) {
        cellX_ = -1;
        window(pictureWindow_[0], pictureWindow_[1], pictureWindow_[2], pictureWindow_[3]);
        clip(pictureScissor_);
    }
    return &e;
}

void Painter::pixels(const Surface& s) {
    const PixelState& p = s.pixel;
    const u32 access = cellX_ < 0 ? accessOf(s) : 0x00000F0F; // There is no depth behind the small images
    if (access != access_) {
        access_ = access;
        const u32 v[4]{access & 255, access >> 8 & 255, access >> 16 & 255, access >> 24};
        w_->one(reg::PictureFlush, 1);
        w_->one(reg::PictureInvalidate, 1);
        w_->run(reg::ColorRead, v, 4);
    }
    const MarkWords marks = marksOf(s);
    set(reg::StencilTest, marks.test, marks_);
    set(reg::StencilOperation, marks.operation, markOperation_);
    set(reg::FaceCulling, p.cull, cull_);
    set(reg::AlphaTest, p.alphaTest, alphaTest_);
    set(reg::DepthColorMask, p.depth, depth_);
    set(reg::BlendFunction, p.blend, blend_);
    set(reg::LogicOperation, p.logic, logic_);
    set(reg::ColorOperation, p.operation, operation_, 7);
}

void Painter::image(unsigned unit, const Image& t, bool divided) {
    static constexpr u32 wrap[4]{0, 2, 3, 0}; // Edge, repeat, mirror
    const unsigned levels = t.levels > 1 ? std::min<unsigned>(t.levels - 1u, (t.maxLevel + 7u) / 8) : 0;
    const u32 v[6]{
        0,
        1u << (16 + t.widthLog2) | 1u << t.heightLog2,
        u32(t.magFilter & 1) << 1 | u32(t.minFilter & 1) << 2 | (t.format == PixelFormat::ETC1 ? 1u << 5 : 0u) | wrap[t.wrapT & 3] << 8 | wrap[t.wrapS & 3] << 12 |
            (levels && t.minFilter >= 4 && (t.flags & ImageBlended || gBlendLevels) ? 1u << 24 : 0u) | (divided ? 3u << 28 : 0u),
        (u32(int(t.levelBias) * 256 / 100) & 0x1FFF) | levels << 16 | (levels ? u32(t.minLevel / 8) << 24 : 0u),
        video_.image(reinterpret_cast<const u8*>(&t) + t.data, t.dataSize, native::bitsPerPixel(t.format) == 4) >> 3,
        u32(t.format),
    };
    u32* kept = unit_[unit];
    unsigned first = 5, last = 0;
    for (unsigned i = 0; i < 5; ++i)
        if (v[i] != kept[i]) first = std::min(first, i), last = i;
    if (first <= last) w_->run(reg::kUnitBorder[unit] + first, v + first, last - first + 1);
    if (v[5] != kept[5]) w_->one(reg::kUnitType[unit], v[5]);
    std::copy(v, v + 6, kept);
}

const Image& Painter::imageOf(const Surface& s, unsigned u, bool ramp) const {
    const Image* t = ramp ? fixed_.fogRamp : s.image[u];
    if (t && t->flags & ImageFrame && t->picture != kOwnPicture) return *fixed_.copies[t->picture];
    if (!t || !t->data) return *fixed_.white;
    // An address that is not a multiple of 128 stops the GPU for good, until the console is started again.
    if ((reinterpret_cast<std::uintptr_t>(t) + t->data) % native::kGpuAlign) {
        // Preserve the guard. Limit diagnostics to the first few distinct headers.
        static const Image* first[12]{};
        if (gCrooked < 5000 && std::find(std::begin(first), std::end(first), t) == std::end(first)) {
            auto* slot = std::find(std::begin(first), std::end(first), nullptr);
            if (slot != std::end(first)) {
                *slot = t;
                std::printf("unaligned image %p offset %ld: %ux%u format %u flags %u bytes %lu unit %u\n",
                            static_cast<const void*>(t), long(t->data), t->width, t->height,
                            unsigned(t->format), t->flags, (unsigned long)t->dataSize, u);
            }
        }
        ++gCrooked;
        return *fixed_.white;
    }
    return *t;
}

// How far away something is for the fog. Towards the sides of the picture the GameCube stretched the distance by a
// table of factors, one for every 32 of its pixels from the middle. The game's table is two straight lines: 260 / 256,
// and from the second place on 240 / 256 and 10 / 256 more at each. By angles instead of pixels it holds for any
// shape of the picture: the tenth place was the edge of the 4:3 one.
void Painter::fog(const Surface& s, float* row) const {
    const float by = 1 / (s.fogEnd - s.fogStart);
    row[0] = row[3] = -by;
    row[1] = -s.fogStart * by;
    if (!s.fogRound) return;
    row[0] *= 260.f / 256;
    row[2] = by * (100.f / 256) * (3.f / 4) * projection_[1][1];
    row[3] *= 240.f / 256;
}

// The rows of hand.v.pica for the three units.
void Painter::coordinatesByHand(const Surface& s, const float* step) {
    const Look& look = *s.look;
    float rows[9][4]{};
    unsigned count = 0;
    switches_ = 0;
    for (unsigned u = 0; u < 3; ++u) {
        if (look.unit[u] == U_None) continue;
        const LookCoordinate& c = look.coordinate[u];
        const bool ramp = look.unit[u] == U_FogRamp;
        float(*row)[4] = rows + 3 * u;
        count = 3 * u + 3;
        if (u || ramp) switches_ |= H_More;
        if (ramp) {                  // From the middle of the first texel to the middle of the last one
            row[2][0] = 0.5f / 256, row[2][1] = 0.5f, row[2][2] = 255.f / 256;
            continue;
        }
        const Image* own = s.image[u];
        const Cover* cover = own && own->flags & ImageFrame ? &covers_[own->picture] : nullptr;
        if (c.generator == Generator::Screen && cover && !u) {
            const float halfWidth = window_[2] / 2, halfHeight = window_[3] / 2;
            row[0][0] = halfHeight / 256, row[0][1] = halfWidth / 512;
            row[0][2] = (float(device::kScreenHeight) - window_[1] - halfHeight) / 256, row[0][3] = 1 - (window_[0] + halfWidth) / 512;
            row[1][0] = -cover->height / 256, row[1][1] = -cover->width / 512;
            row[1][2] = cover->uEnd, row[1][3] = cover->vEnd;
            switches_ |= H_Behind;
            continue;
        }
        if (c.generator != Generator::Texture0 && c.generator != Generator::Texture1) continue;
        const Image& t = imageOf(s, u, false);
        const auto (*m)[4] = s.texture[u] ? s.texture[u]->m : kUnit.m;
        const unsigned n = c.generator == Generator::Texture1;
        const float size[2]{t.flags & ImageWholeS ? 1.f : float(t.width) / float(1u << (t.widthLog2 + t.halved)), t.flags & ImageWholeT ? 1.f : float(t.height) / float(1u << (t.heightLog2 + t.halved))};
        for (unsigned r = 0; r < 2; ++r) {
            // Of a copy of the picture u runs up and v to the left.
            const unsigned from = cover ? 1 - r : r;
            const float by = cover ? (r ? cover->v1 : cover->u1) : size[r];
            row[r][2 * n] = m[from][0] * step[n] * by, row[r][2 * n + 1] = m[from][1] * step[n] * by;
            row[2][r] = (m[from][2] + m[from][3]) * by + (cover ? (r ? cover->v0 : cover->u0) : 0.f);
        }
    }
    if (count) uniforms(R_Texture, count, rows);
}

void Painter::surface(const Surface& s, const float* step, bool byHand) {
    const bool short_ = byHand && plain(s);
    if (last_ == &s && plain_ == short_ && lastStep_[0] == step[0] && lastStep_[1] == step[1]) return;
    last_ = &s;
    plain_ = short_;
    lastStep_[0] = step[0], lastStep_[1] = step[1];
    Words& w = *w_;
    const Look& look = *s.look;
    std::uint8_t v[P_Count];
    parametersOf(look, s.colors, v);
    pixels(s);

    // ---- Images and coordinates
    u32 bools = 0, units = 0, grey = 0;
    measures_ = false;
    for (unsigned u = 0; u < 3; ++u) {
        measured_[u].rows = 0;
        if (look.unit[u] == U_None) continue;
        const LookCoordinate& c = look.coordinate[u];
        const bool ramp = look.unit[u] == U_FogRamp;
        const Image& t = imageOf(s, u, ramp);
        const bool divided = c.projective && u == 0;
        image(u, t, divided);
        units |= 1u << u;
        if (t.format == PixelFormat::L8 || t.format == PixelFormat::L4) grey |= 1u << u;
        if (plain_) continue;

        const float sx = t.flags & ImageWholeS ? 1.f : float(t.width) / float(1u << (t.widthLog2 + t.halved));
        const float sy = t.flags & ImageWholeT ? 1.f : float(t.height) / float(1u << (t.heightLog2 + t.halved));
        float rows[2][4]{};
        const auto (*m)[4] = s.texture[u] ? s.texture[u]->m : kUnit.m;
        u32 from = 0;
        switch (ramp ? Generator::Fog : c.generator) {
        case Generator::Texture0:
        case Generator::Texture1:
        case Generator::Texture2: {
            const unsigned n = c.generator != Generator::Texture0;
            if (c.generator == Generator::Texture2 && u == 2) bools |= 1u << 15;
            const Image* own = s.image[u];
            const Cover* cover = own && own->flags & ImageFrame ? &covers_[own->picture] : nullptr;
            for (unsigned r = 0; r < 2; ++r) {
                const unsigned q = cover ? 1 - r : r;
                const float size = cover ? (r ? cover->v1 : cover->u1) : r ? sy : sx;
                rows[r][0] = m[q][0] * step[n] * size, rows[r][1] = m[q][1] * step[n] * size;
                rows[r][3] = (m[q][2] + m[q][3]) * size + (cover ? (r ? cover->v0 : cover->u0) : 0.f);
            }
            from = n ? 3 : 1;
            break;
        }
        case Generator::Position:
        case Generator::Normal: { // Its rows depend on the mesh's matrices: measured()
            const Image* own = s.image[u];
            const Cover* cover = own && own->flags & ImageFrame ? &covers_[own->picture] : nullptr;
            measured_[u] = {u8(divided ? 3 : 2), c.generator == Generator::Normal, cover, {cover ? 1 : sx, cover ? 1 : sy, 1}};
            measures_ = true;
            continue;
        }
        case Generator::Fog: // From the middle of the first texel to the middle of the last one
            rows[0][0] = 255.f / 256, rows[0][3] = 0.5f / 256, rows[1][3] = 0.5f;
            from = 4;
            break;
        case Generator::Light:
            rows[0][0] = sx, rows[1][1] = sy;
            break;
        default: break;
        }
        bools |= from * (S_Unit0 << 3 * u);
        uniforms(R_Texture + 3 * u, 2, rows);
    }
    set(reg::UnitConfig, units | 1u << 12, units_, 0xB);

    // ---- Stages
    for (unsigned i = 0; i < 6; ++i) {
        u32 x[5];
        if (i < look.stageCount) {
            const LookStage& t = look.stage[i];
            x[0] = t.source;
            x[1] = grey ? greyOperand(t.source, t.operand, grey) : t.operand;
            x[2] = t.combiner;
            x[3] = u32(v[t.constant[0]]) | u32(v[t.constant[1]]) << 8 | u32(v[t.constant[2]]) << 16 | u32(v[t.constant[3]]) << 24;
            x[4] = t.scale;
        } else std::copy(kIdle, kIdle + 5, x);
        u32* kept = stage_[i];
        unsigned first = 5, last = 0;
        for (unsigned k = 0; k < 5; ++k)
            if (x[k] != kept[k]) first = std::min(first, k), last = k, kept[k] = x[k];
        if (first <= last) w.run(reg::kStage[i] + first, x + first, last - first + 1);
    }
    set(reg::CombinerBuffer, u32(look.bufferUpdate & 15) << 8 | u32(look.bufferUpdate >> 4) << 12, buffer_, 7);
    set(reg::CombinerBufferColor, u32(v[look.bufferColor[0]]) | u32(v[look.bufferColor[1]]) << 8 | u32(v[look.bufferColor[2]]) << 16 | u32(v[look.bufferColor[3]]) << 24, bufferColor_);

    // ---- The colour of the vertices
    float rows[R_Pick - R_Fog][4]{};
    const auto row = [&](unsigned r) -> float* { return rows[r - R_Fog]; };
    if (s.fogEnd > s.fogStart) fog(s, row(R_Fog));
    if (look.flags & LookFogInPrimary) bools |= S_FogInAlpha;
    float pick[4][4]{};
    bool raster = false, mixed = false;
    for (unsigned c = 0; c < 4; ++c) {
        const float low = kShare[v[look.low[c]]], high = kShare[v[look.high[c]]];
        const unsigned from = look.select[c];
        if (from == 4) { row(R_Low)[c] = high; continue; }
        row(R_Low)[c] = low;
        row(R_Slope)[c] = pick[c][from & 3] = high - low;
        if (high != low) raster = true, mixed |= from != c;
    }
    const bool shades = look.coordinate[0].generator == Generator::Light || look.coordinate[1].generator == Generator::Light || look.coordinate[2].generator == Generator::Light;
    unsigned count = R_MaterialFixed - R_Fog;
    if (shades || (raster && readsRaster(look))) {
        for (unsigned c = 0; c < 4; ++c) {
            const u32 channel = s.channel[c == 3];
            if (channel & ChannelVertexMaterial) row(R_MaterialVertex)[c] = 1.f / 255;
            else row(R_MaterialFixed)[c] = kShare[s.colors.material[c]];
        }
        count = R_Ambient - R_Fog;
        const u32 lit = (s.channel[0] | s.channel[1]) & ChannelLit;
        if (lit) {
            bools |= S_Lit | S_Normals;
            unsigned last = 0;
            for (unsigned c = 0; c < 4; ++c) row(R_Ambient)[c] = s.channel[c == 3] & ChannelLit ? kShare[s.colors.ambient[c]] : 1.f;
            for (unsigned n = 0; n < 2; ++n) {
                float* place = row(R_LightPlace0 + 2 * n);
                float* color = row(R_LightColor0 + 2 * n);
                place[1] = 1; // A light that is not there still needs a direction
                const u32 bit = ChannelLit | ChannelLight0 << n;
                const bool rgb = (s.channel[0] & bit) == bit, alpha = (s.channel[1] & bit) == bit;
                const Light* light = s.light[n];
                if (!light || (!rgb && !alpha)) continue;
                last = n;
                apply(view_, light->place, place);
                const float far = std::max({std::fabs(place[0]), std::fabs(place[1]), std::fabs(place[2])});
                if (far > 1e6f) for (unsigned c = 0; c < 3; ++c) place[c] *= 1e6f / far; // The sun: the square of its distance must fit the GPU's numbers
                place[3] = light->fall;
                for (unsigned c = 0; c < 3; ++c) color[c] = rgb ? light->color[c] : 0.f;
                color[3] = alpha ? light->color[3] : 0.f;
            }
            if (last) bools |= S_SecondLight;
            count = (last ? R_LightPlace1 + 2 : R_LightPlace0 + 2) - R_Fog;
        }
        if (mixed) {
            bools |= S_Picks;
            uniforms(R_Pick, 4, pick);
        }
    }
    uniforms(R_Fog, count, rows);
    if (plain_) coordinatesByHand(s, step);
    else switches_ = bools;
}

// The matrices of coordinates made from places and normals. As on the disc they start from the vertex as it is in
// the file and follow one joint, the material's. Models the original bent itself (Pose::bent) start from the bent
// vertex, which the vertex program has in front of the eye.
void Painter::measured(const Surface& s, const Pose& pose, unsigned joint, const float* origin) {
    for (unsigned u = 0; u < 3; ++u) {
        const Unit& unit = measured_[u];
        if (!unit.rows) continue;
        const bool world = s.worldTextures >> u & 1;
        const auto& t = s.texture[u] ? s.texture[u]->m : kUnit.m;
        Matrix spare;
        const Matrix* from = &kUnit;
        bool odd = false;
        if (s.reserved >> u & 1) from = &kUnit;
        else if (pose.bent) from = world ? &back_ : &kUnit;
        else if (world) spare = pose.eye ? product(back_, *inFront(pose, joint, spare, odd)) : inWorld(pose, joint), from = &spare;
        else from = inFront(pose, joint, spare, odd);
        const auto& m = from->m;
        float rows[3][4];
        for (unsigned r = 0; r < unit.rows; ++r) {
            const float x = t[r][0] * unit.size[r], y = t[r][1] * unit.size[r], z = t[r][2] * unit.size[r];
            for (unsigned k = 0; k < 4; ++k) rows[r][k] = x * m[0][k] + y * m[1][k] + z * m[2][k];
            if (unit.normal) rows[r][3] = 0;
            else if (!pose.bent) rows[r][3] += rows[r][0] * origin[0] + rows[r][1] * origin[1] + rows[r][2] * origin[2];
            rows[r][3] += t[r][3] * unit.size[r];
        }
        if (const Cover* c = unit.cover) // Of a copy of the picture u runs up and v to the left
            for (unsigned k = 0; k < 4; ++k) {
                const float one = unit.rows == 3 ? rows[2][k] : float(k == 3), across = rows[0][k];
                rows[0][k] = rows[1][k] * c->u1 + one * c->u0;
                rows[1][k] = across * c->v1 + one * c->v0;
            }
        uniforms(R_Texture + 3 * u, unit.rows, rows);
        const u32 bits = pose.bent ? (unit.normal ? 5 : 7) : (unit.normal ? 6 : 2);
        switches_ = (switches_ & ~(7u * (S_Unit0 << 3 * u))) | bits * (S_Unit0 << 3 * u);
        if (pose.bent && unit.normal) switches_ |= S_Normals;
    }
}

void Painter::switches(bool odd) {
    // Stretched normals and the measured coordinates are known only at this point.
    const u32 flags = switches_ | (odd && !plain_ && switches_ & S_Normals ? u32(S_Stretched) : 0u);
    const u32 program = plain_ ? fixed_.entry[1] : sceneEntry(flags, units_, fixed_.entry[0]);
    set(reg::VertexEntry, program, entry_);
    set(reg::Bools, 0x7FFF0000 | flags, bools_);
}

Painter::MeshPlace Painter::placeOf(const Shape& s, const u8* base, const void* vertices) {
    return {vertices ? device::physical(vertices) : video_.mesh(base + s.vertices, s.vertexCount * s.stride), video_.mesh(base + s.indices, s.indexCount * 2)};
}

void Painter::vertices(u32 at, u32 flags, unsigned stride) {
    const u32 place = at - kVideoMemory;
    const u32 key = flags | u32(stride) << 16;
    if (key == format_) {
        w_->one(reg::VertexBuffer0, place);
        return;
    }
    format_ = key;
    // Slots: position, normal with the matrix, two coordinates, colour. A slot the mesh does not have is fixed.
    enum : u32 { Byte = 1, Short = 2, Float = 3 };
    u32 formats = Float | 2 << 2, missing = 0, order = 0, parts = 1;
    const auto slot = [&](unsigned n, bool there, u32 type, unsigned size) {
        if (!there) { missing |= 1u << n; return; }
        formats |= (type | (size - 1) << 2) << 4 * n;
        order |= n << 4 * parts++;
    };
    slot(1, flags & (ShapeNormal | ShapeSkin | ShapeMovement), Short, 4);
    slot(2, flags & ShapeTexture0, flags & ShapeTexture0Float ? Float : Short, 2);
    slot(3, flags & ShapeTexture1, flags & ShapeTexture1Float ? Float : Short, flags & ShapeTexture2 ? 4 : 2);
    slot(4, flags & ShapeColor, Byte, 4);
    const u32 format[2]{formats, missing << 16 | 4u << 28};
    w_->run(reg::VertexFormatLow, format, 2);
    // The GPU keeps these values where it puts those of a vertex: a mesh that has the slot leaves its last one there.
    // Azahar does not do that.
    const u32 buffer[3]{place, order, u32(stride) << 16 | parts << 28};
    w_->run(reg::VertexBuffer0, buffer, 3);
    constants(missing);
}

void Painter::palette(const Matrix* const* m, unsigned count) {
    const float (*rows[kGroupMatrices])[4];
    for (unsigned i = 0; i < count; ++i) rows[i] = m[i]->m;
    w_->matrices(R_Palette, count, rows);
}

void Painter::indexed(u32 at, u32 count, bool strip) {
    constexpr auto h = [](unsigned r, unsigned mask = 15) { return u32(mask << 16 | r); };
    const u32 words[]{
        strip ? 0x100u : 0x300u, h(reg::PrimitiveConfig, 2),
        1, h(reg::PrimitiveRestart),
        0x80000000u | (at - kVideoMemory), h(reg::IndexBuffer),
        count, h(reg::VertexCount),
        0, h(reg::FirstVertex),
        strip ? 0u : 0x100u, h(reg::GeometryConfig, 2),
        strip ? 0u : 0x100u, h(reg::GeometryConfig2, 2),
        0, h(reg::StartDraw, 1),
        1, h(reg::DrawElements),
        1, h(reg::StartDraw, 1),
        0, h(reg::GeometryConfig, 2),
        0, h(reg::GeometryConfig2, 2),
        1, h(reg::VertexFunction),
        0, h(reg::PrimitiveConfig, 8),
        0, h(reg::PrimitiveConfig, 8),
    };
    w_->copy(words, std::size(words));
    ++count_.draws;
    count_.triangles += strip ? count - 2 : count / 3;
}

void Painter::arrays(unsigned primitive, u32 count) {
    constexpr auto h = [](unsigned r, unsigned mask = 15) { return u32(mask << 16 | r); };
    const u32 words[]{
        primitive, h(reg::PrimitiveConfig, 2),
        1, h(reg::PrimitiveRestart),
        0x80000000u, h(reg::IndexBuffer),
        count, h(reg::VertexCount),
        0, h(reg::FirstVertex),
        1, h(reg::GeometryConfig2, 1),
        0, h(reg::StartDraw, 1),
        1, h(reg::DrawArrays),
        1, h(reg::StartDraw, 1),
        0, h(reg::GeometryConfig2, 1),
        1, h(reg::VertexFunction),
    };
    w_->copy(words, std::size(words));
    ++count_.draws;
    count_.triangles += primitive ? count - 2 : count / 3;
}

// The six sides of the view as planes in the space `pose` brings to the eye.
void Painter::planesOf(const Matrix& pose, float (&planes)[6][4]) const {
    const auto& p = projection_;
    const auto& side = side_;
    for (unsigned i = 0; i < 6; ++i) {
        float a[4];
        for (unsigned k = 0; k < 4; ++k) {
            switch (i) {
            case 0: a[k] = side[0] * p[3][k] + p[0][k]; break;
            case 1: a[k] = side[1] * p[3][k] - p[0][k]; break;
            case 2: a[k] = side[2] * p[3][k] + p[1][k]; break;
            case 3: a[k] = side[3] * p[3][k] - p[1][k]; break;
            case 4: a[k] = p[3][k] + p[2][k]; break;
            default: a[k] = -p[2][k]; break;
            }
        }
        for (unsigned k = 0; k < 4; ++k) planes[i][k] = a[0] * pose.m[0][k] + a[1] * pose.m[1][k] + a[2] * pose.m[2][k];
        planes[i][3] += a[3];
    }
}
namespace {
// A child box only needs tests against the planes its parent straddles.
// Zero means fully visible, so whole shapes can skip the cluster walk.
constexpr unsigned kPlanes = 0x3f, kOutside = 0x40;
inline unsigned crossing(const float (&planes)[6][4], const float* c, const float* e, unsigned active) {
    unsigned pending = 0;
    for (; active; active &= active - 1) {
        const unsigned i = __builtin_ctz(active);
        const auto& p = planes[i];
        const float d = p[0]*c[0] + p[1]*c[1] + p[2]*c[2] + p[3];
        const float span = std::fabs(p[0])*e[0] + std::fabs(p[1])*e[1] + std::fabs(p[2])*e[2];
        if (d < -span) return kOutside;
        if (d < span) pending |= 1u << i;
    }
    return pending;
}

// A skinned group has no fixed world-space box. Its vertex palette is
// immutable, so bound the vertices of each slot once, then move those
// boxes with the actual matrices for either picture of a step.
struct BoneBox { float center[3], half[3]; };
unsigned boundsPicture;
// Long strips of terrain, especially in translucent passes, can span
// several sides of the view. Preserve their exact order. Cache four
// smaller boxes for the same indices and reuse them across materials.
constexpr unsigned kPieces = 4;
struct Parts {
    const u8* vertices;
    const u16* indices;
    unsigned epoch, stamp, count, stride;
    BoneBox boxes[kPieces];
};

const Parts* partsFor(const u8* base, const Shape& s, const Cluster& c) {
    if (c.indexCount < 144 || c.indexCount > 3 * kClusterTriangles || s.sources ||
        s.stride < 12 || c.firstIndex > s.indexCount || c.indexCount > s.indexCount - c.firstIndex) return nullptr;
    const u8* v = base + s.vertices;
    const auto* indices = reinterpret_cast<const u16*>(base + s.indices) + c.firstIndex;
    static Parts entries[1024];
    const unsigned epoch = videoFileEpoch();
    const unsigned bucket = ((u32(indices) >> 1) * 2654435761u) >> 22;
    Parts* free = nullptr;
    for (unsigned n = 0; n < 6; ++n) {
        Parts& slot = entries[(bucket + n) & 1023];
        if (slot.epoch == epoch && slot.indices == indices && slot.vertices == v &&
            slot.count == c.indexCount && slot.stride == s.stride) {
            slot.stamp = boundsPicture;
            return &slot;
        }
        if (!free && (slot.epoch != epoch || boundsPicture - slot.stamp > 8)) free = &slot;
    }
    static unsigned last, scanned;
    if (last != boundsPicture) { last = boundsPicture; scanned = 0; }
    if (!free || scanned >= 4096 || !inVideoFile(v, s.vertexCount * s.stride) ||
        !inVideoFile(indices, c.indexCount * 2)) return nullptr;
    scanned += c.indexCount;
    free->epoch = 0;
    unsigned i = 0;
    for (unsigned j = 0; j < kPieces; ++j) {
        const unsigned end = (c.indexCount / 3 * (j + 1) / kPieces) * 3;
        float lo[3]{1e30f,1e30f,1e30f}, hi[3]{-1e30f,-1e30f,-1e30f};
        for (; i < end; ++i) {
            if (indices[i] >= s.vertexCount) return nullptr;
            float x[3];
            std::memcpy(x, v + indices[i] * s.stride, sizeof x);
            for (unsigned k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], x[k]);
                hi[k] = std::max(hi[k], x[k]);
            }
        }
        auto& b = free->boxes[j];
        for (unsigned k = 0; k < 3; ++k) {
            b.center[k] = .5f * (hi[k] + lo[k]);
            b.half[k] = hi[k] - b.center[k] + .25f + std::fabs(b.center[k]) * .0005f;
        }
    }
    free->vertices = v;
    free->indices = indices;
    free->count = c.indexCount;
    free->stride = s.stride;
    free->stamp = boundsPicture;
    free->epoch = epoch;
    return free;
}


struct SkinBox {
    const u8* verts;
    const u16* indices;
    unsigned count, epoch, mask, stamp;
    BoneBox bones[kGroupMatrices];
};
const SkinBox* boundsFor(const u8* base, const Shape& s, const Group& g, unsigned picture) {
    if (g.indexCount < 300 || g.indexCount > 24000 || !g.matrixCount ||
        g.matrixCount > kGroupMatrices || s.stride < 20 || s.sources) return nullptr;
    const auto* v = base + s.vertices;
    const auto* indices = reinterpret_cast<const u16*>(base + s.indices) + g.firstIndex;
    static SkinBox entries[256];
    const unsigned epoch = videoFileEpoch();
    const unsigned bucket = ((u32(indices) >> 1) * 2654435761u) >> 24;
    SkinBox* free = nullptr;
    for (unsigned n = 0; n < 6; ++n) {
        SkinBox& slot = entries[(bucket + n) & 255];
        if (slot.epoch == epoch && slot.indices == indices && slot.verts == v && slot.count == g.indexCount) {
            slot.stamp = picture;
            return &slot;
        }
        if (!free && (slot.epoch != epoch || picture - slot.stamp > 8)) free = &slot;
    }
    // Amortise first use. Drawing without a box is always safe.
    static unsigned last, scanned;
    if (last != picture) { last = picture; scanned = 0; }
    if (!free || scanned >= 12000 || !inVideoFile(v, s.vertexCount * s.stride) ||
        !inVideoFile(indices, g.indexCount * 2)) return nullptr;
    scanned += g.indexCount;
    SkinBox& slot = *free;
    slot.epoch = 0;
    slot.mask = 0;
    for (unsigned i = 0; i < g.indexCount; ++i) {
        if (indices[i] >= s.vertexCount) return nullptr;
        const u8* p = v + indices[i] * s.stride;
        u16 row;
        std::memcpy(&row, p + 18, sizeof row);
        const unsigned k = row / 3;
        if (row % 3 || k >= g.matrixCount) return nullptr;
        float x[3];
        std::memcpy(x, p, sizeof x);
        BoneBox& box = slot.bones[k];
        const bool seen = slot.mask & (1u << k);
        for (unsigned j = 0; j < 3; ++j) {
            if (!seen || x[j] < box.center[j]) box.center[j] = x[j];
            if (!seen || x[j] > box.half[j]) box.half[j] = x[j];
        }
        slot.mask |= 1u << k;
    }
    for (unsigned bits = slot.mask; bits; bits &= bits - 1) {
        BoneBox& b = slot.bones[__builtin_ctz(bits)];
        for (int j = 0; j < 3; ++j) {
            b.center[j] = .5f * (b.center[j] + b.half[j]);
            b.half[j] = b.half[j] - b.center[j] + 0.01f;
        }
    }
    slot.indices = indices;
    slot.verts = v;
    slot.count = g.indexCount;
    slot.stamp = picture;
    slot.epoch = epoch;
    return &slot;
}
} // namespace

void Painter::mesh(const MeshEntry& e) {
    const auto* base = reinterpret_cast<const u8*>(e.model);
    const Shape& s = reinterpret_cast<const Shape*>(base + e.model->shapes)[e.shape];
    if (!s.indexCount) return;
    const Surface& look = *e.surface;
    const Pose& pose = *e.pose;
    const auto* group = reinterpret_cast<const Group*>(base + e.model->groups) + s.firstGroup;
    const auto* table = reinterpret_cast<const u16*>(base + e.model->matrixTable);
    motion(0);

    if (s.flags & ShapeSkin) {
        MeshPlace place{};
        bool ready = false;
        for (unsigned g = 0; g < s.groupCount; ++g) {
            if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
            Matrix spare[kGroupMatrices];
            const Matrix* m[kGroupMatrices];
            bool odd = false;
            for (unsigned k = 0; k < group[g].matrixCount; ++k) m[k] = inFront(pose, table[group[g].firstMatrix + k], spare[k], odd);
            if (!e.vertices && cellX_ < 0) {
                if (const auto* bounds = boundsFor(base, s, group[g], boundsPicture)) {
                    float lo[3]{1e30f,1e30f,1e30f}, hi[3]{-1e30f,-1e30f,-1e30f};
                    for (unsigned mask = bounds->mask; mask; mask &= mask - 1) {
                        const unsigned k = __builtin_ctz(mask);
                        const BoneBox& box = bounds->bones[k];
                        float c[3];
                        apply(*m[k], box.center, c);
                        for (int j = 0; j < 3; ++j) {
                            const float* a = m[k]->m[j];
                            const float h = std::fabs(a[0])*box.half[0] + std::fabs(a[1])*box.half[1] + std::fabs(a[2])*box.half[2];
                            lo[j] = std::min(lo[j], c[j]-h);
                            hi[j] = std::max(hi[j], c[j]+h);
                        }
                    }
                    float planes[6][4], center[3], half[3];
                    planesOf(kUnit, planes);
                    for (int j = 0; j < 3; ++j) {
                        center[j] = (hi[j]+lo[j])*.5f;
                        half[j] = (hi[j]-lo[j])*.5f + 2.f + std::fabs(center[j])*.001f;
                    }
                    if (crossing(planes, center, half, kPlanes) == kOutside) { count_.culled += group[g].indexCount / 3; continue; }
                }
            }
            if (!ready) {
                surface(look, s.textureStep, false);
                if (measures_) measured(look, pose, s.joint, s.origin);
                place = placeOf(s, base, e.vertices);
                vertices(place.vertices, s.flags, s.stride);
                ready = true;
            }
            switches(odd);
            palette(m, group[g].matrixCount);
            indexed(place.indices + 2 * group[g].firstIndex, group[g].indexCount, false);
        }
        return;
    }
    bool ready = false;
    MeshPlace place{};
    for (unsigned g = 0; g < s.groupCount; ++g) {
        Matrix m;
        bool odd = false;
        m = *inFront(pose, table[group[g].firstMatrix], m, odd);
        if (s.matrixKind) faceEye(s.matrixKind, m), odd = uneven(m);
        float origin[3];
        apply(m, s.origin, origin);
        for (unsigned i = 0; i < 3; ++i) m.m[i][3] = origin[i];
        float planes[6][4];
        unsigned active = 0;
        const bool boxed = !e.vertices && s.groupCount == 1 && (s.extent[0] > 0 || s.extent[1] > 0 || s.extent[2] > 0);
        if (boxed) {
            static constexpr float zero[3]{};
            planesOf(m, planes);
            active = crossing(planes, zero, s.extent, kPlanes);
            if (active == kOutside) {
                count_.culled += s.indexCount / 3;
                return;
            }
        }
        if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
        if (!ready) {
            surface(look, s.textureStep, false);
            if (measures_) measured(look, pose, s.joint, s.origin);
            place = placeOf(s, base, e.vertices);
            vertices(place.vertices, s.flags, s.stride);
            ready = true;
        }
        switches(odd);
        const Matrix* one = &m;
        palette(&one, 1);
        if (!s.clusterCount || !active) {
            indexed(place.indices + 2 * group[g].firstIndex, group[g].indexCount, false);
            continue;
        }
        // Runs of clusters in view go out as one draw.
        const auto* cluster = reinterpret_cast<const Cluster*>(base + e.model->clusters) + s.firstCluster;
        u32 from = 0, count = 0;
        const auto send = [&] {
            if (!count) return;
            if (w_->room(kGroupRoom)) indexed(place.indices + 2 * from, count, false);
            else count_.overflow = true;
            count = 0;
        };
        for (unsigned n = 0; n < s.clusterCount; ++n) {
            const Cluster& c = cluster[n];
            const unsigned edge = crossing(planes, c.center, c.extent, active);
            if (edge == kOutside) {
                count_.culled += c.indexCount / 3;
                send();
                continue;
            }
            const Parts* parts = edge && cellX_ < 0 ? partsFor(base, s, c) : nullptr;
            if (!parts) {
                if (!count) from = c.firstIndex;
                count += c.indexCount;
                continue;
            }
            unsigned first = 0;
            for (unsigned j = 0; j < kPieces; ++j) {
                const auto& b = parts->boxes[j];
                const unsigned end = (c.indexCount / 3 * (j + 1) / kPieces) * 3;
                if (crossing(planes, b.center, b.half, edge) == kOutside) {
                    count_.culled += (end - first) / 3;
                    send();
                } else {
                    if (!count) from = c.firstIndex + first;
                    count += end - first;
                }
                first = end;
            }
        }
        send();
    }
}

// One shape for every matrix of the pose: its file holds as many copies as a draw shall take at most.
void Painter::copies(const MeshEntry& e) {
    const auto* base = reinterpret_cast<const u8*>(e.model);
    const Shape& s = *reinterpret_cast<const Shape*>(base + e.model->shapes);
    const Pose& pose = *e.pose;
    const unsigned most = std::min<unsigned>(e.model->drawMatrixCount, kGroupMatrices);
    if (!most) return;
    motion(0);
    surface(*e.surface, s.textureStep, false);
    if (measures_) measured(*e.surface, pose, 0, s.origin);
    const MeshPlace place = placeOf(s, base);
    vertices(place.vertices, s.flags, s.stride);
    for (unsigned done = 0; done < pose.count; done += most) {
        if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
        const unsigned count = std::min(pose.count - done, most);
        Matrix spare[kGroupMatrices];
        const Matrix* m[kGroupMatrices];
        bool odd = false;
        for (unsigned k = 0; k < count; ++k) m[k] = inFront(pose, done + k, spare[k], odd);
        switches(odd);
        palette(m, count);
        indexed(place.indices, s.indexCount / most * count, false);
    }
}

void Painter::batch(const BatchEntry& e) {
    static constexpr float step[2]{1, 1}, origin[3]{};
    Matrix spare;
    bool odd = false;
    const Matrix* m = inFront(*e.pose, 0, spare, odd);
    surface(*e.surface, step, true);
    if (measures_) measured(*e.surface, *e.pose, 0, origin);
    switches(odd);
    motion(e.flags & ShapeMovement ? vertexPart_ : 0.f);
    vertices(device::physical(e.vertices), e.flags, e.stride);
    palette(&m, 1);
    if (e.indices) return indexed(device::physical(e.indices), e.count, false);
    switch (e.primitive) {
    case Primitive::Triangles: arrays(0, e.count); break;
    case Primitive::Strip: arrays(0x100, e.count); break;
    case Primitive::Fan: arrays(0x200, e.count); break;
    case Primitive::Quads:
        for (u32 done = 0; done < e.count; done += 4 * kQuads) {
            const u32 part = std::min<u32>(e.count - done, 4 * kQuads);
            if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
            if (done) vertices(device::physical(static_cast<const u8*>(e.vertices) + done * e.stride), e.flags, e.stride);
            indexed(device::physical(fixed_.quads), part / 4 * 6, false);
        }
        break;
    }
}

void Painter::mistQuad(const Surface& s) {
    // In target coordinates, with no change to the scene camera or its pose cache.
    static constexpr float identity[4][4]{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    static constexpr float step[2]{1, 1};
    uniforms(R_Projection, 4, identity);
    surface(s, step, true);
    switches(false);
    motion(0);
    vertices(device::physical(fixed_.screenQuad), Vertex::kFlags, sizeof(Vertex));
    const Matrix* m = &kUnit;
    palette(&m, 1);
    indexed(device::physical(fixed_.quads), 6, false);
    sendProjection();
    last_ = nullptr;
}

void Painter::mist(const BatchEntry& e) {
    // The field is only valid for the whole view. Preserve the direct path
    // for other viewports, including original-aspect comparisons.
    if (!fixed_.mist || cellX_ >= 0 || window_[0] != 0 || window_[1] != 0 ||
        window_[2] != device::kScreenWidth || window_[3] != device::kScreenHeight ||
        !w_->room(3 * (kSurfaceRoom + kGroupRoom) + 192)) {
        batch(e);
        return;
    }
    Words& w = *w_;
    const auto& t = device::mist();
    w.one(reg::PictureFlush, 1);
    target(t);
    const u32 viewport[]{float24(t.width / 2.f), float31(2.f / t.width) << 1,
                         float24(t.height / 2.f), float31(2.f / t.height) << 1};
    w.run(reg::ViewportWidth, viewport, 4);
    w.one(reg::ViewportPlace, 0);
    w.one(reg::ScissorMode, 0);
    last_ = nullptr;
    static constexpr auto zero = hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Fixed), hand::Nothing}});
    static constexpr auto clear = hand::surface(zero, hand::pixels(hand::Opaque, hand::NoDepth));
    mistQuad(clear);

    // Accumulate source-over into transparent black in the original order.
    // The field contains premultiplied RGB and the coverage of all layers.
    Surface fog = *e.surface;
    fog.pixel.blend = blendWord(Factor::SourceAlpha, Factor::OneMinusSourceAlpha,
                                Factor::One, Factor::OneMinusSourceAlpha);
    fog.pixel.depth |= kWriteAlpha;
    BatchEntry clouds = e;
    clouds.surface = &fog;
    batch(clouds);

    w.one(reg::PictureFlush, 1);
    target(device::screen());
    w.one(reg::UnitConfig, 1u << 16, 4);
    last_ = nullptr;
    window(0, 0, device::kScreenWidth, device::kScreenHeight);
    clip(scissor_);
    static constexpr auto image = hand::look({{hand::keep(hand::Image0), hand::keep(hand::Image0)}});
    Surface overlay = hand::surface(image, hand::pixels({Factor::One, Factor::OneMinusSourceAlpha}, hand::NoDepth));
    overlay.image[0] = fixed_.mist;
    mistQuad(overlay);
}

// Ends the list so far; the next one goes on with the state that this one leaves.
void Painter::endList(unsigned copy, const ReadEntry* read) {
    Words& w = *w_;
    w.one(reg::PictureFlush, 1);
    w.one(reg::PictureInvalidate, 1);
    if (copy == device::kNoCopy) w.one(reg::EarlyDepthClear, 1);
    w.finish();
    count_.part[count_.parts++] = {listStart_, std::size_t(w.at() - listStart_), copy, read ? read->to : nullptr, read ? read->first : u16(0), read ? read->columns : u16(0)};
    listStart_ = w.at();
}

// Whether something that is drawn after a copy shows it, up to the next copy of its kind.
static bool shows(const CopyEntry& c) {
    const Surface* before = nullptr;
    for (const Entry* e = c.next; e; e = e->next) {
        const Surface* s = nullptr;
        if (e->kind == Kind::Mesh || e->kind == Kind::Copies) s = static_cast<const MeshEntry*>(e)->surface;
        else if (e->kind == Kind::Batch) s = static_cast<const BatchEntry*>(e)->surface;
        else if (e->kind == Kind::Copy && static_cast<const CopyEntry*>(e)->copy == c.copy) return false;
        if (!s || s == before) continue;
        before = s;
        for (unsigned u = 0; u < 3; ++u)
            if (s->look->unit[u] != U_None && s->image[u] && s->image[u]->flags & ImageFrame && s->image[u]->picture == u8(c.copy)) return true;
    }
    return false;
}

void Painter::copy(const CopyEntry& c) {
    if (count_.parts + 1 >= device::kMostParts) return;
    if (!c.looked) c.shown = shows(c), c.looked = true;
    if (!c.shown && !c.keep) return;
    // The buffer's columns run up the screen and its rows to the left, the lowest row in memory being the screen's
    // right edge. Behind the picture's upper and right edge the image holds nothing: a half-size copy ends a screen
    // pixel earlier there, so that the linear filter does not reach over.
    const float width = float(device::kScreenWidth), height = float(device::kScreenHeight), rim = c.copy == Copy::Soft ? 1.f : 0.f;
    const float across = (width - rim) / width / 512, up = (height - rim) / height / 256;
    covers_[unsigned(c.copy)] = {(height - rim) / 256 - c.y * up, -c.height * up, 1 - c.x * across, -c.width * across,
                                 (height - std::max(rim, 0.5f)) / 256, 1 - (width - std::max(rim, 0.5f)) / 512, c.width, c.height};
    endList(unsigned(c.copy));
    w_->one(reg::UnitConfig, 1u << 16, 4); // The image changes under its address
    last_ = nullptr;
}

Count Painter::paint(const Record& record, bool halfway, bool first, Words& out) {
    ++boundsPicture;
    w_ = &out;
    halfway_ = halfway;
    first_ = first;
    count_ = {};
    listStart_ = out.at();
    view_ = half_ = back_ = kUnit;
    moving_ = false;
    vertexPart_ = 0;
    ++stamp_;
    used_ = 0;
    video_.begin();
    start();
    window(0, 0, device::kScreenWidth, device::kScreenHeight);
    ScissorEntry whole{};
    whole.width = device::kScreenWidth, whole.height = device::kScreenHeight;
    clip(whole);
    constexpr float across = float(device::kScreenWidth) / 512, up = float(device::kScreenHeight) / 256;
    covers_[kOwnPicture] = {up, -up, 1, -across, up - 0.5f / 256, 1 - across + 0.5f / 512, float(device::kScreenWidth), float(device::kScreenHeight)};
    for (const Entry* e = record.first; e; e = e->next) {
        if (!out.room(kSurfaceRoom + kGroupRoom + 32)) {
            count_.overflow = true;
            break;
        }
        const unsigned before = count_.draws;
        const Entry* const source = e;
        switch (e->kind) {
        case Kind::Camera: eye(*static_cast<const CameraEntry*>(e)->eye); break;
        case Kind::Viewport: {
            const auto& v = *static_cast<const ViewportEntry*>(e);
            window(v.x, v.y, v.width, v.height);
            break;
        }
        case Kind::Scissor: clip(*static_cast<const ScissorEntry*>(e)); break;
        case Kind::Mesh: mesh(*static_cast<const MeshEntry*>(e)); break;
        case Kind::Copies: copies(*static_cast<const MeshEntry*>(e)); break;
        case Kind::Batch: batch(*static_cast<const BatchEntry*>(e)); break;
        case Kind::Mist: mist(*static_cast<const BatchEntry*>(e)); break;
        case Kind::Copy: copy(*static_cast<const CopyEntry*>(e)); break;
        case Kind::Read: {
            const auto* read = static_cast<const ReadEntry*>(e);
            const bool own = read->columns == kWholePicture; // Both pictures of the step show it
            if ((halfway && !own) || count_.parts + 1 >= device::kMostParts) break;
            endList(own ? device::kKeep : read->columns ? device::kReadDepth : device::kRead, read);
            if (own) w_->one(reg::UnitConfig, 1u << 16, 4), last_ = nullptr; // The image changes under its address
            break;
        }
        case Kind::Silhouette: e = silhouette(*static_cast<const SilhouetteEntry*>(e)); break;
        }
        if (notes)
            for (unsigned d = before; d < std::min(count_.draws, kNotes); ++d) notes[d] = source;
    }
    endList(device::kNoCopy);
    count_.words = unsigned(out.size());
    return count_;
}

} // namespace render
