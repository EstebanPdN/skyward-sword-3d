// Two times of one place in the same picture (render.hpp).
#ifndef WW_RENDER_ZONE_HPP
#define WW_RENDER_ZONE_HPP

#include "render/render.hpp"

namespace render {

// An upright cylinder that parts the world in two, each a time of its own: until zone(nullptr) only what lies inside
// shows of all that is drawn, or only what lies outside. The test is an image of the cylinder from above, whose alpha falls
// through one half at the edge. It takes a free unit of the look and a stage. A mesh that covers what is behind it and has
// none is drawn twice: its depth with the test, then all of it at that same depth. Of the rest the fog makes room, which
// then has to be drawn apart, or an image that only adds light or darkens. A look with none of these is drawn whole.
// What is drawn inside sets kZoneMark (Marks) where it shows. Who has opened the inside clears that mark at the end; no
// other marks may be in use meanwhile.
constexpr unsigned kZoneMark = 7;
struct Zone {
    const native::Image* round;
    Matrix fromEye;                  // From in front of the eye to the image
    bool inside;
};
void zone(const Zone* zone);         // Must stay until the step has been drawn
bool zoned();
bool zoneTookFog();                  // From the last surface drawn

} // namespace render

#endif // WW_RENDER_ZONE_HPP
