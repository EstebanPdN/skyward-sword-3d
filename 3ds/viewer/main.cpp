// Shows converted models with the port's renderer, without the game, and measures what drawing them costs.
//
// scenes.txt in the viewer's folder on the SD card says what to show. Each scene is drawn for a number of steps; its
// averages go to the log and its last picture to a BMP file. Run through forge.test the results go back to the Mac.
#include "../system/log.hpp"
#include "model.hpp"
#include "render/render.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>

extern "C" {
u32 __stacksize__ = 128 * 1024, __ctru_heap_size = 16 * 1024 * 1024, __ctru_linear_heap_size = 64 * 1024 * 1024;
int ft_begin(void) __attribute__((weak));
int ft_finish(int passed, const char* detail) __attribute__((weak));
unsigned gProgress;
unsigned ft_game_progress(void) { return gProgress; }
}

namespace {

using namespace viewer;
using port::log;
using render::Matrix;

constexpr const char* kFolder = "romfs:";
constexpr const char* kResults = "sdmc:/3ds/SkywardSword";
constexpr double kTicksPerMs = 268111.856;

struct Placed {
    const LoadedModel* model;
    Matrix root;
    bool sky;                        // Moves with the eye
    bool bent;                       // Reflections follow each vertex's own joint
    int parent{-1};                  // Of the scene's models: it hangs on that one's joint
    unsigned joint{};
    const LoadedAnim* anim{};
    float speed{1};                  // Frames of the animation (30 a second) for each step
    struct Hold { unsigned joint; int parent; unsigned parentJoint; };
    std::vector<Hold> holds;         // Joints that follow another model's
    std::uint32_t shown{~0u};        // Materials, a bit each
};
struct Scene {
    std::string name;
    std::vector<Placed> models;
    float light[3]{20000, 30000, 20000};
    float eye[3]{0, 300, 1000}, target[3]{0, 100, 0};
    float radius{}, height{}, turn{}; // Orbit about the target instead of a fixed eye
    float angle{};                   // Of the view, upright, in degrees
    float fogStart{}, fogEnd{};
    std::uint8_t fogColor[4]{160, 200, 255, 255};
    u32 clear{0x8CB4F0FF};
    unsigned steps{60};
    unsigned layers{}, images{};     // Fill test: full pictures one over the other, images read for each pixel
    unsigned image{};                // Which of the last model's
    float repeat{1};                 // How often it repeats across the picture
    bool blend{}, video{};           // video: its pixels lie in the GPU's own memory
    bool small{};                    // Into 8 x 8 pixels, which leaves the vertices' cost alone
};

std::vector<std::unique_ptr<LoadedModel>> gModels;
std::vector<std::unique_ptr<LoadedAnim>> gAnims;
std::vector<Scene> gScenes;
std::string gOutput;
bool gForge, gBySelf;

const LoadedModel* modelNamed(const std::string& name) {
    for (const auto& m : gModels)
        if (m->name == name) return m.get();
    auto m = load(std::string(kFolder) + "/" + name + ".wmdl");
    if (!m) {
        log("cannot load %s\n", name.c_str());
        return nullptr;
    }
    m->name = name;
    gModels.push_back(std::move(m));
    return gModels.back().get();
}

const LoadedAnim* animNamed(const std::string& name) {
    for (const auto& a : gAnims)
        if (a->name == name) return a.get();
    auto a = loadAnim(std::string(kFolder) + "/" + name + ".wanm");
    if (!a) {
        log("cannot load the animation %s\n", name.c_str());
        return nullptr;
    }
    a->name = name;
    gAnims.push_back(std::move(a));
    return gAnims.back().get();
}

int modelIn(const Scene& s, const char* name) {
    for (std::size_t i = 0; i < s.models.size(); ++i)
        if (s.models[i].model->name == name) return int(i);
    return -1;
}

bool readScenes() {
    std::FILE* f = std::fopen((std::string(kFolder) + "/scenes.txt").c_str(), "r");
    if (!f) return false;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        char word[32]{}, name[128]{};
        int used = 0;
        if (std::sscanf(line, "%31s %n", word, &used) < 1 || word[0] == '#') continue;
        const char* rest = line + used;
        const std::string w = word;
        if (w == "auto") { gBySelf = true; continue; }
        if (w == "scene") {
            std::sscanf(rest, "%127s", name);
            gScenes.emplace_back();
            gScenes.back().name = name;
            continue;
        }
        if (gScenes.empty()) continue;
        Scene& s = gScenes.back();
        if (w == "model" || w == "sky") {
            float x = 0, y = 0, z = 0, turn = 0, size = 1;
            int bent = 0;
            std::sscanf(rest, "%127s %f %f %f %f %f %d", name, &x, &y, &z, &turn, &size, &bent);
            if (const LoadedModel* m = modelNamed(name)) s.models.push_back({m, placed(x, y, z, turn, size), w == "sky", bent != 0});
        } else if (w == "on") { // name parent joint: on a joint of a model of this scene
            char parent[64]{};
            unsigned joint = 0;
            std::sscanf(rest, "%127s %63s %u", name, parent, &joint);
            const LoadedModel* m = modelNamed(name);
            const int i = modelIn(s, parent);
            if (m && i >= 0 && joint < s.models[std::size_t(i)].model->pose.size()) {
                s.models.push_back({m, placed(0, 0, 0, 0, 1), false, false});
                s.models.back().parent = i, s.models.back().joint = joint;
            }
        } else if (w == "hold") { // name joint parent joint: a joint follows another model's
            char parent[64]{};
            unsigned joint = 0, other = 0;
            std::sscanf(rest, "%127s %u %63s %u", name, &joint, parent, &other);
            const int i = modelIn(s, name), k = modelIn(s, parent);
            if (i >= 0 && k >= 0 && k < i && other < s.models[std::size_t(k)].model->pose.size()) s.models[std::size_t(i)].holds.push_back({joint, k, other});
        } else if (w == "show") { // name materials...: only these
            const int i = modelIn(s, (std::sscanf(rest, "%127s", name), name));
            if (i >= 0) {
                std::uint32_t bits = 0;
                char* at = const_cast<char*>(rest) + std::strlen(name);
                for (char* end; ; at = end) {
                    const unsigned long n = std::strtoul(at, &end, 10);
                    if (end == at) break;
                    if (n < 32) bits |= 1u << n;
                }
                s.models[std::size_t(i)].shown = bits;
            }
        } else if (w == "anim") { // name animation speed
            char which[64]{};
            float speed = 1;
            std::sscanf(rest, "%127s %63s %f", name, which, &speed);
            const int i = modelIn(s, name);
            if (i >= 0) s.models[std::size_t(i)].anim = animNamed(which), s.models[std::size_t(i)].speed = speed;
        } else if (w == "eye") std::sscanf(rest, "%f %f %f %f %f %f", &s.eye[0], &s.eye[1], &s.eye[2], &s.target[0], &s.target[1], &s.target[2]);
        else if (w == "orbit") std::sscanf(rest, "%f %f %f %f %f %f", &s.target[0], &s.target[1], &s.target[2], &s.radius, &s.height, &s.turn);
        else if (w == "angle") std::sscanf(rest, "%f", &s.angle);
        else if (w == "light") std::sscanf(rest, "%f %f %f", &s.light[0], &s.light[1], &s.light[2]);
        else if (w == "fog") {
            unsigned r = 0, g = 0, b = 0;
            std::sscanf(rest, "%f %f %u %u %u", &s.fogStart, &s.fogEnd, &r, &g, &b);
            s.fogColor[0] = u8(r), s.fogColor[1] = u8(g), s.fogColor[2] = u8(b);
        } else if (w == "clear") s.clear = u32(std::strtoul(rest, nullptr, 16));
        else if (w == "steps") s.steps = unsigned(std::atoi(rest));
        else if (w == "small") s.small = true;
        else if (w == "fill") {
            unsigned blend = 0, video = 0;
            std::sscanf(rest, "%u %u %u %u %f %u", &s.layers, &s.images, &blend, &s.image, &s.repeat, &video);
            s.blend = blend, s.video = video;
        } else log("scenes.txt: what is \"%s\"?\n", word);
    }
    std::fclose(f);
    return !gScenes.empty();
}

// ---- Drawing ----

float gPoseMs; // What the joints of the last step cost

void drawModels(const Scene& s, float eyeX, float eyeZ, unsigned step) {
    static std::vector<const Matrix*> before; // Of each of the scene's models, one step ago
    static const Scene* last;
    static unsigned lastStep;
    if (last != &s || lastStep + 1 != gProgress) before.assign(s.models.size(), nullptr);
    last = &s, lastStep = gProgress;

    auto* light = render::keep<render::Light>();
    if (!light) return;
    std::copy(s.light, s.light + 3, light->place);
    light->color[0] = 1, light->color[1] = light->color[2] = light->color[3] = 0;
    std::vector<render::Pose*> poses(s.models.size());
    std::vector<const Matrix*> world(s.models.size(), nullptr);
    const u64 start = svcGetSystemTick();
    for (std::size_t i = 0; i < s.models.size(); ++i) {
        const Placed& p = s.models[i];
        const std::size_t count = p.model->pose.size();
        Matrix root = p.root;
        if (p.sky) root.m[0][3] += eyeX, root.m[2][3] += eyeZ;
        if (p.parent >= 0 && world[std::size_t(p.parent)]) root = world[std::size_t(p.parent)][p.joint];
        auto* m = render::keep<Matrix>(count);
        auto* pose = render::keep<render::Pose>();
        if (!m || !pose) continue;
        const std::vector<Matrix>* from = &p.model->pose;
        if (p.anim || !p.holds.empty()) {
            static std::vector<Matrix> moved;
            static std::vector<Held> held;
            held.clear();
            for (const Placed::Hold& h : p.holds) // Its root stands at the world's middle, so the place holds as it is
                if (world[std::size_t(h.parent)]) held.push_back({u16(h.joint), world[std::size_t(h.parent)][h.parentJoint]});
            float frame = 0;
            if (p.anim) {
                const float length = float(p.anim->head().frames);
                frame = float(step) * p.speed;
                frame = p.anim->head().loops ? std::fmod(frame, length) : std::min(frame, length);
            }
            poseOf(*p.model, p.anim, frame, held.data(), unsigned(held.size()), moved);
            from = &moved;
        }
        for (std::size_t k = 0; k < count; ++k) m[k] = multiply(root, (*from)[k]);
        *pose = {m, before[i], nullptr, u16(count), false, p.bent, 0, 0};
        before[i] = m;
        world[i] = m;
        poses[i] = pose;
    }
    gPoseMs = float(double(svcGetSystemTick() - start) / kTicksPerMs);
    for (unsigned pass = 0; pass < 2; ++pass)
        for (std::size_t i = 0; i < s.models.size(); ++i) {
            const LoadedModel& model = *s.models[i].model;
            for (const Part& part : model.parts) {
                const native::Material& material = model.materials()[part.material];
                if (part.material < 32 && !(s.models[i].shown >> part.material & 1)) continue;
                if (material.hidden || (material.mode == 4) != (pass == 1)) continue;
                auto* surface = render::keep<render::Surface>();
                if (!surface) return;
                surfaceOf(model, part.material, *surface);
                surface->light[0] = light;
                if (s.fogEnd > s.fogStart && material.hasFog && !s.models[i].sky) {
                    surface->fogStart = s.fogStart, surface->fogEnd = s.fogEnd;
                    std::copy(s.fogColor, s.fogColor + 4, surface->colors.fog);
                }
                render::mesh(surface, poses[i], *model.file, part.shape);
            }
        }
}

// Full pictures over each other, to learn what a pixel costs.
void drawLayers(const Scene& s) {
    static native::Look look;
    static bool made;
    if (!made) {
        made = true;
        look.unit[0] = look.unit[1] = look.unit[2] = native::U_None;
    }
    auto* l = render::keep<native::Look>();
    auto* kept = render::keep<render::Surface>();
    if (!l || !kept) return;
    *l = look;
    l->stageCount = 1;
    for (unsigned c = 0; c < 4; ++c) l->high[c] = native::P_One, l->select[c] = u8(c);
    // Colour of the vertices times each image, one stage for each.
    render::Surface& f = *kept;
    f = {};
    const native::Image* image = nullptr;
    for (const Placed& p : s.models)
        if (s.image < p.model->file->imageCount) image = p.model->images() + s.image;
    if (image && s.video) {
        static native::Image copy;
        static const native::Image* from;
        static void* pixels;
        if (from != image) {
            render::finish();
            vramFree(pixels);
            from = image;
            copy = *image;
            const u32 size = (image->dataSize + 127) & ~127u;
            pixels = vramAlloc(size);
            if (pixels) {
                GX_TextureCopy(reinterpret_cast<u32*>(reinterpret_cast<std::uintptr_t>(image) + image->data), 0, static_cast<u32*>(pixels), 0, size, 8);
                svcSleepThread(20'000'000);
                copy.data = std::int32_t(reinterpret_cast<std::uintptr_t>(pixels) - reinterpret_cast<std::uintptr_t>(&copy));
            } else log("no video memory for an image of %lu bytes\n", size), copy = *image, copy.data = image->data + std::int32_t(reinterpret_cast<std::uintptr_t>(image) - reinterpret_cast<std::uintptr_t>(&copy));
        }
        image = &copy;
    }
    for (unsigned i = 0; i < std::max(1u, s.images); ++i) {
        native::LookStage& t = l->stage[i];
        const u32 last = i ? 15 : 0;  // The stage before, or the vertex colour
        t.source = last | (i < s.images ? 3 + i : last) << 4;
        t.source |= t.source << 16;
        t.operand = 0;
        t.combiner = i < s.images ? 1 | 1 << 16 : 0; // Times, or as it is
        l->stageCount = u8(i + 1);
        if (i < s.images) {
            l->unit[i] = u8(i);
            l->coordinate[i] = {native::Generator::Texture0, 0xFF, 0, 0};
            f.image[i] = image;
        }
    }
    f.look = l;
    f.channel[0] = f.channel[1] = native::ChannelVertexMaterial;
    f.pixel = {native::alphaWord(native::Compare::Always, 0), native::kBlending, native::kNoBlend, 0, native::depthWord(native::Compare::Always, native::kWriteColor | native::kWriteAlpha | native::kWriteDepth), 0};
    if (s.blend) {
        f.pixel.blend = native::blendWord(native::Factor::SourceAlpha, native::Factor::OneMinusSourceAlpha);
        f.pixel.depth = native::depthWord(native::Compare::GreaterEqual, native::kWriteColor);
    }
    for (unsigned n = 0; n < s.layers; ++n) {
        auto* v = render::vertices<render::Vertex>(4);
        if (!v) return;
        const u8 a = 64;
        const float r = s.repeat, u = r * 0.6f; // The picture is less high than wide
        v[0] = {-1, -1, -0.5f, 0, 0, {255, 128, 128, a}};
        v[1] = {1, -1, -0.5f, r, 0, {128, 255, 128, a}};
        v[2] = {1, 1, -0.5f, r, u, {128, 128, 255, a}};
        v[3] = {-1, 1, -0.5f, 0, u, {255, 255, 255, a}};
        render::batch(&f, render::eye(), render::Primitive::Quads, v, 4);
    }
}

void drawStep(const Scene& s, float degrees, unsigned step) {
    float eye[3]{s.eye[0], s.eye[1], s.eye[2]};
    if (s.radius > 0) {
        const float a = degrees * 0.01745329252f;
        eye[0] = s.target[0] + std::sin(a) * s.radius, eye[1] = s.target[1] + s.height, eye[2] = s.target[2] + std::cos(a) * s.radius;
    }
    render::clearColor(s.clear);
    if (s.layers) {
        static constexpr float plain[4][4]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
        render::flat(plain);
        drawLayers(s);
        return;
    }
    Matrix view = lookAt(eye, s.target);
    float projection[4][4];
    perspective(s.angle > 0 ? s.angle : 60.f, 400.f / 240, 1.f, 160000.f, projection);
    render::camera(render::Slot::Scene, view, projection);
    if (s.small) render::viewport(196, 116, 8, 8);
    drawModels(s, eye[0], eye[2], step);
}

// ---- Results ----

void savePicture(const std::string& path) {
    static u8* pixels;
    if (!pixels) pixels = static_cast<u8*>(std::malloc(render::kCaptureBytes));
    if (!pixels || !render::capture(pixels)) { log("no picture for %s\n", path.c_str()); return; }
    u8 head[54]{'B', 'M'};
    const auto put = [&](unsigned at, u32 v) { std::memcpy(head + at, &v, 4); };
    put(2, 54 + render::kCaptureBytes), put(10, 54), put(14, 40), put(18, 400), put(22, 240), put(26, 1 | 24 << 16), put(34, render::kCaptureBytes);
    if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(head, 1, sizeof head, f);
        std::fwrite(pixels, 1, render::kCaptureBytes, f);
        std::fclose(f);
    }
}

void runScene(const Scene& s) {
    double record = 0, joints = 0, build = 0, gpu = 0, clear = 0, transfer = 0;
    unsigned counted = 0;
    float worstGpu = 0, worstBuild = 0;
    render::Numbers first{}, n{};
    u64 from = 0;
    for (unsigned i = 0; i < s.steps && aptMainLoop(); ++i, ++gProgress) {
        render::beginStep();
        const u64 start = svcGetSystemTick();
        drawStep(s, s.turn * float(i), i);
        const float ms = float(double(svcGetSystemTick() - start) / kTicksPerMs);
        render::endStep();
        n = render::numbers();
        if (i == 10) first = n, from = svcGetSystemTick();
        if (i >= 10) {
            record += ms, joints += gPoseMs, build += n.buildMs, gpu += n.gpuMs, clear += n.clearMs, transfer += n.transferMs;
            worstGpu = std::max(worstGpu, n.gpuMs), worstBuild = std::max(worstBuild, n.buildMs);
            ++counted;
        }
    }
    const double seconds = double(svcGetSystemTick() - from) / kTicksPerMs / 1000;
    render::finish();
    for (int i = 0; i < 4; ++i) gspWaitForVBlank();
    if (!counted) return;
    const double k = 1.0 / counted;
    log("%-14s %5.1f pictures/s, late %u | GPU %6.2f ms (most %.2f; clear %.2f, copy %.2f) | build %5.2f ms (most %.2f) | record %5.2f ms (joints %.2f) | %u draws, %u triangles (%u left out), %u words, step %u + %u bytes, lost %u\n",
        s.name.c_str(), (n.pictures - first.pictures) / seconds, n.late - first.late, gpu * k, worstGpu, clear * k, transfer * k, build * k, worstBuild, record * k, joints * k,
        n.draws, n.triangles, n.culledTriangles, n.words, n.recordBytes, n.vertexBytes, n.lost);
    savePicture(gOutput + "/" + s.name + ".bmp");
    std::printf("%-12s %4.1f/s GPU%5.2f CPU%5.2f\n  %u piezas %u tri (-%u)\n", s.name.c_str(), (n.pictures - first.pictures) / seconds, gpu * k, build * k + record * k, n.draws, n.triangles, n.culledTriangles);
}

} // namespace

int main() {
    osSetSpeedupEnable(true);
    gForge = ft_begin && ft_begin();
    gOutput = gForge ? "sdmc:/3ds/forge.test/out" : kResults;
    if (!gForge) mkdir("sdmc:/3ds", 0777), mkdir(gOutput.c_str(), 0777);
    romfsInit();
    port::startLog((gOutput + "/log.txt").c_str());
    port::catchCrashes();
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
    consoleInit(GFX_BOTTOM, nullptr);
    bool isNew = false;
    APT_CheckNew3DS(&isNew);
    log("Skyward Sword 3DS viewer. New 3DS: %s. Free: %lu KB linear, %lu KB video memory\n", isNew ? "yes" : "no", linearSpaceFree() / 1024, vramSpaceFree() / 1024);
    std::printf("Skyward Sword 3DS: prueba de dibujo\n\n");

    bool passed = false;
    if (!readScenes()) log("no scenes: %s/scenes.txt\n", kFolder), std::printf("No scenes.txt\n");
    else if (!render::start([](const char* line) { log("%s", line); })) log("the renderer did not start\n"), std::printf("The renderer did not start\n");
    else {
        log("%u models, %u scenes. Free: %lu KB linear, %lu KB video memory\n", unsigned(gModels.size()), unsigned(gScenes.size()), linearSpaceFree() / 1024, vramSpaceFree() / 1024);
        passed = true;
        if (gBySelf || gForge) {
            for (const Scene& s : gScenes) runScene(s);
        } else {
            std::size_t at = 0;
            float degrees = 0;
            while (aptMainLoop()) {
                hidScanInput();
                const u32 down = hidKeysDown();
                if (down & KEY_START) break;
                if (down & KEY_R) at = (at + 1) % gScenes.size();
                if (down & KEY_L) at = (at + gScenes.size() - 1) % gScenes.size();
                if (down & KEY_A) runScene(gScenes[at]);
                circlePosition pad;
                hidCircleRead(&pad);
                degrees += std::abs(int(pad.dx)) > 20 ? float(pad.dx) / 40 : gScenes[at].turn;
                render::beginStep();
                drawStep(gScenes[at], degrees, gProgress);
                render::endStep();
                if (++gProgress % 15 == 0) {
                    const render::Numbers n = render::numbers();
                    std::printf("\x1b[4;1H%-20s\nGPU   %6.2f ms\nBuild %6.2f ms\nDraws %6u\nTriangles %6u (-%u)   \nPictures %u, late %u   \nL R: scene, A: measure\n", gScenes[at].name.c_str(), n.gpuMs, n.buildMs, n.draws, n.triangles, n.culledTriangles, n.pictures, n.late);
                }
            }
        }
        const render::Numbers n = render::numbers();
        log("interrupts: fills %u %u, screens %u %u, copies %u, lists %u\n", n.interrupts[0], n.interrupts[1], n.interrupts[2], n.interrupts[3], n.interrupts[4], n.interrupts[5]);
        render::stop();
    }
    log("end\n");
    port::stopLog();
    gfxExit();
    if (gForge) return ft_finish(passed, "viewer") ? 0 : 1;
    return 0;
}
