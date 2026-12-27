#ifndef SW_RENDER_ANIM_FORMAT_H
#define SW_RENDER_ANIM_FORMAT_H
// An animation of a model's joints (the game's CHR0 files), as the converter writes it for the console.
//
// The keys keep the game's packed forms: Link's 400 animations would not fit in memory as plain matrices.
// Everything is little-endian; offsets count from the start of the file.
#include <cstdint>

namespace native {

constexpr std::uint32_t kAnimMagic = 0x4D4E4157; // "WANM"
constexpr std::uint16_t kAnimVersion = 1;

enum class Track : std::uint8_t {
    Rest,       // As the model has it
    Constant,   // The value itself
    Keys32,     // KeyHead, KeyScale, then u32 each: frame 8 bits, value 12, slope 12 (signed, 5 of them fraction)
    Keys48,     // KeyHead, KeyScale, then Key48 each
    Keys96,     // KeyHead, then Key96 each
    Steps8,     // KeyScale, then a u8 for each frame and one more
    Steps16,    // The same with u16
    Steps32,    // A float for each frame and one more
};
struct KeyHead { std::uint16_t count, pad; float inverseRange; };
struct KeyScale { float scale, offset; };
struct Key48 { std::int16_t frame; std::uint16_t value; std::int16_t slope; }; // frame: 5 bits fraction; slope: 8
struct Key96 { float frame, value, slope; };
static_assert(sizeof(Key48) == 6);

struct JointTracks {
    Track kind[9];               // Size, turn (degrees), place; x y z of each
    std::uint8_t pad[3];
    std::uint32_t value[9];      // A float's bits, or where the keys start
};
struct Anim {
    std::uint32_t magic;
    std::uint16_t version, jointCount; // As many as the model it was made for, in its order
    std::uint16_t frames, loops;
    std::uint32_t joints, size;
};

} // namespace native

#endif // SW_RENDER_ANIM_FORMAT_H
