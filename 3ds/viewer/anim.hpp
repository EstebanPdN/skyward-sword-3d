// Plays the joint animations the converter wrote (.wanm).
#ifndef SW_VIEWER_ANIM_HPP
#define SW_VIEWER_ANIM_HPP

#include "render/anim_format.h"

#include <memory>
#include <string>

namespace viewer {

struct LoadedAnim {
    std::string name;
    std::unique_ptr<std::uint8_t[]> memory;
    const native::Anim& head() const { return *reinterpret_cast<const native::Anim*>(memory.get()); }
};
std::unique_ptr<LoadedAnim> loadAnim(const std::string& path);

// Size, turn (degrees) and place of a joint. What the animation leaves alone stays as it comes in.
void sample(const LoadedAnim& anim, unsigned joint, float frame, float (&values)[9]);

} // namespace viewer

#endif // SW_VIEWER_ANIM_HPP
