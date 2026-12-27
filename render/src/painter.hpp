// Turns what the game drew in a step into the PICA's commands for one picture.
#ifndef WW_RENDER_PAINTER_HPP
#define WW_RENDER_PAINTER_HPP

#include "device.hpp"
#include "record.hpp"
#include "video.hpp"

#include <vector>

namespace render {

// What every picture needs and no step brings.
struct Fixed {
    std::vector<u32> program;        // Words that load the vertex programs
    u32 entry[2]{};                  // Where each starts: scene.v.pica, hand.v.pica
    const native::Image* copies[device::kCopies]{}; // Of the picture itself (render::Copy)
    const native::Image* silhouettes{};
    const native::Image* mist{};
    const Vertex* screenQuad{};
    const native::Image* fogRamp{};  // Alpha rises evenly from 0 to 1 along s
    const native::Image* white{};
    const u16* quads{};              // Corners 0 1 2 0 2 3, 4 5 6 4 6 7, ... for kQuads quads
};
constexpr unsigned kQuads = 4096;

unsigned crookedImages();            // How often an image was left out because of its address

struct Count {
    unsigned draws{}, triangles{}, culled{}, words{};
    bool overflow{};
    unsigned parts{};                // The picture's lists
    device::Part part[device::kMostParts]{};
};

class Painter {
public:
    explicit Painter(const Fixed& fixed) : fixed_(fixed), made_(kMade), state_(kMade) {}
    // `halfway`: the moment between the last step and this one, instead of this one. `first`: the step's first picture.
    Count paint(const Record& record, bool halfway, bool first, Words& out);
    static constexpr unsigned kNotes = 2048;
    VideoMemory& video() { return video_; }
    const Entry** notes{};           // For render::costs(): the entry that each drawing comes from

private:
    static constexpr unsigned kMade = 4096; // Matrices kept in front of an eye; more are made again for each use

    void start();
    void target(const device::Target& t);
    void eye(const Eye& e);
    void window(float x, float y, float width, float height);
    void clip(const ScissorEntry& e);
    const Entry* silhouette(const SilhouetteEntry& e);
    void copy(const CopyEntry& e);
    void surface(const Surface& s, const float* step, bool byHand); // step: of coordinates 0 and 1
    void coordinatesByHand(const Surface& s, const float* step);
    void fog(const Surface& s, float* row) const;
    const native::Image& imageOf(const Surface& s, unsigned unit, bool ramp) const;
    void endList(unsigned copy, const ReadEntry* read = nullptr);
    void measured(const Surface& s, const Pose& pose, unsigned joint, const float* origin);
    void switches(bool uneven);
    void motion(float part);
    void image(unsigned unit, const native::Image& image, bool divided);
    void vertices(u32 at, u32 flags, unsigned stride); // `at`: as the GPU sees it
    struct MeshPlace { u32 vertices, indices; };
    MeshPlace placeOf(const native::Shape& s, const u8* base, const void* vertices = nullptr);
    void constants(u32 slots);
    void pixels(const Surface& s);
    Matrix inWorld(const Pose& pose, unsigned number) const;
    const Matrix* inFront(const Pose& pose, unsigned number, Matrix& spare, bool& uneven);
    void palette(const Matrix* const* m, unsigned count);
    void indexed(u32 at, u32 count, bool strip);
    void arrays(unsigned primitive, u32 count);
    void mesh(const MeshEntry& e);
    void copies(const MeshEntry& e);
    void batch(const BatchEntry& e);
    void mist(const BatchEntry& e);
    void mistQuad(const Surface& s);
    void sendProjection();
    void uniforms(unsigned first, unsigned count, const float (*values)[4]);
    void clipSides();
    float side_[4]{1, 1, 1, 1};
    void planesOf(const Matrix& pose, float (&planes)[6][4]) const;
    void set(unsigned r, u32 value, u32& kept, unsigned mask = 15) {
        if (kept == value) return;
        kept = value;
        w_->one(r, value, mask);
    }

    const Fixed& fixed_;
    VideoMemory video_;
    Words* w_{};
    Count count_{};
    bool halfway_{}, first_{};

    // The eye of the entries that follow.
    float projection_[4][4]{};       // Upright, for the test of what is outside
    Matrix view_{};                  // From the world to in front of the eye, in this picture
    Matrix back_{};                  // The other way
    Matrix half_{};                  // From in front of the eye at the step to in front of it in this picture
    bool moving_{};                  // This picture lies between two steps
    float vertexPart_{};             // Of the movement of vertices that have their own
    float window_[4]{};              // Left, top, width, height
    // Where the small image being drawn into starts, from the lowest row of its target; below 0: the picture itself.
    int cellX_{-1}, cellY_{};
    float pictureWindow_[4]{};       // The picture's window and scissor, for when it goes on
    ScissorEntry scissor_{}, pictureScissor_{};
    // What part of the screen the coordinates 0 to 1 of a copy of the picture cover: u = u0 + u1 t, v = v0 + v1 s (the
    // copy lies on its side); and the last places in it that hold a picture. Copies outlive the picture they show.
    struct Cover { float u0, u1, v0, v1, uEnd, vEnd, width, height; };
    Cover covers_[device::kCopies + 1]{}; // The last one: of kOwnPicture
    u32* listStart_{};

    // Matrices of poses in front of this eye, made when they are first used.
    std::vector<Matrix> made_;
    std::vector<u8> state_;          // Of each: 0 not made, 1 made, 3 made and no good for normals
    u32 stamp_{};                    // Counts eyes; a pose that has it has its place in made_
    u32 used_{};

    // The surface that the registers hold, and what is left to do for each mesh with it.
    const Surface* last_{};
    float lastStep_[2]{};
    bool plain_{};                   // hand.v.pica draws it
    u32 switches_{};                 // Of the vertex program
    struct Unit { u8 rows; bool normal; const Cover* cover; float size[3]; };
    Unit measured_[3]{};             // Units whose coordinates start from places or normals; rows 0: does not
    bool measures_{};

    // Registers as they were last written; a value no register takes stands for "unknown".
    static constexpr u32 kUnknown = 0xDEADBEEF;
    u32 uniformMask_{};
    float uniforms_[28][4]{};        // Projection through movement, after the joint palette
    u32 stage_[6][5]{};
    u32 unit_[3][6]{};
    u32 units_{}, bools_{}, buffer_{}, bufferColor_{}, format_{}, entry_{};
    u32 alphaTest_{}, operation_{}, blend_{}, logic_{}, depth_{}, cull_{}, marks_{}, markOperation_{};
    u32 access_{};
    float motion_{};
};

} // namespace render

#endif // WW_RENDER_PAINTER_HPP
