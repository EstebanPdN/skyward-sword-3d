#include "anim.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace viewer {
namespace {

using namespace native;

float asFloat(std::uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return f; }

// The game's curve between two keys (nw4r::g3d, HermiteInterpolation).
float between(float v0, float t0, float v1, float t1, float s, float d) {
    const float r = s - 1;
    return v0 + s * (s * ((2 * s - 3) * (v0 - v1))) + d * r * (r * t0 + s * t1);
}

struct Read32 {
    const std::uint32_t* k; KeyScale by;
    float frame(int i) const { return float(k[i] >> 24); }
    float value(int i) const { return by.scale * float(k[i] >> 12 & 0xFFF) + by.offset; }
    float slope(int i) const { return float(std::int32_t(k[i] << 20) >> 20) * (1.f / 32); }
};
struct Read48 {
    const Key48* k; KeyScale by;
    float frame(int i) const { return float(k[i].frame) * (1.f / 32); }
    float value(int i) const { return by.scale * float(k[i].value) + by.offset; }
    float slope(int i) const { return float(k[i].slope) * (1.f / 256); }
};
struct Read96 {
    const Key96* k;
    float frame(int i) const { return k[i].frame; }
    float value(int i) const { return k[i].value; }
    float slope(int i) const { return k[i].slope; }
};

template <class Keys> float onKeys(const Keys& k, const KeyHead& head, float frame) {
    const int last = head.count - 1;
    if (frame <= k.frame(0)) return k.value(0);
    if (k.frame(last) <= frame) return k.value(last);
    // Keys lie about evenly, so the first guess is nearly right.
    int i = std::clamp(int((frame - k.frame(0)) * float(head.count) * head.inverseRange), 0, last - 1);
    while (i > 0 && frame < k.frame(i)) --i;
    while (i < last - 1 && k.frame(i + 1) <= frame) ++i;
    const float f0 = k.frame(i), d = frame - f0;
    if (d == 0) return k.value(i);
    return between(k.value(i), k.slope(i), k.value(i + 1), k.slope(i + 1), d / (k.frame(i + 1) - f0), d);
}
template <class T> float onSteps(const T* v, KeyScale by, unsigned frames, float frame) {
    if (frame <= 0) return float(v[0]) * by.scale + by.offset;
    const unsigned i = unsigned(frame);
    if (i >= frames) return float(v[frames]) * by.scale + by.offset;
    const float a = float(v[i]) * by.scale + by.offset, b = float(v[i + 1]) * by.scale + by.offset;
    return a + (b - a) * (frame - float(i));
}

} // namespace

void sample(const LoadedAnim& anim, unsigned joint, float frame, float (&values)[9]) {
    const Anim& h = anim.head();
    const std::uint8_t* base = anim.memory.get();
    const JointTracks& t = reinterpret_cast<const JointTracks*>(base + h.joints)[joint];
    for (unsigned c = 0; c < 9; ++c) {
        if (c == 1 && t.kind[1] == t.kind[0] && t.value[1] == t.value[0]) { values[1] = values[0]; continue; } // The same in every direction
        if (c == 2 && t.kind[2] == t.kind[0] && t.value[2] == t.value[0]) { values[2] = values[0]; continue; }
        const std::uint8_t* p = base + t.value[c];
        const auto& head = *reinterpret_cast<const KeyHead*>(p);
        const auto scaleAt = [&](unsigned skip) { return *reinterpret_cast<const KeyScale*>(p + skip); };
        switch (t.kind[c]) {
        case Track::Rest: break;
        case Track::Constant: values[c] = asFloat(t.value[c]); break;
        case Track::Keys32: values[c] = onKeys(Read32{reinterpret_cast<const std::uint32_t*>(p + 16), scaleAt(8)}, head, frame); break;
        case Track::Keys48: values[c] = onKeys(Read48{reinterpret_cast<const Key48*>(p + 16), scaleAt(8)}, head, frame); break;
        case Track::Keys96: values[c] = onKeys(Read96{reinterpret_cast<const Key96*>(p + 8)}, head, frame); break;
        case Track::Steps8: values[c] = onSteps(p + 8, scaleAt(0), h.frames, frame); break;
        case Track::Steps16: values[c] = onSteps(reinterpret_cast<const std::uint16_t*>(p + 8), scaleAt(0), h.frames, frame); break;
        case Track::Steps32: values[c] = onSteps(reinterpret_cast<const float*>(p), KeyScale{1, 0}, h.frames, frame); break;
        }
    }
}

std::unique_ptr<LoadedAnim> loadAnim(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::rewind(f);
    auto a = std::make_unique<LoadedAnim>();
    a->memory.reset(new std::uint8_t[std::size_t(size)]);
    const bool read = std::fread(a->memory.get(), 1, std::size_t(size), f) == std::size_t(size);
    std::fclose(f);
    if (!read || size < long(sizeof(Anim)) || a->head().magic != kAnimMagic || a->head().version != kAnimVersion || a->head().size != std::uint32_t(size)) return nullptr;
    return a;
}

} // namespace viewer
