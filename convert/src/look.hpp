#pragma once
// The look compiler: turns a material's colour program into PICA combiner stages.
//
// The disc describes a surface's colour as up to sixteen steps, each d +- mix(a, b, c). The PICA has six stages
// with other operations, three images, one constant colour a stage and one spare register. The compiler reads the
// steps as one expression, simplifies it, and searches for the shortest list of stages that computes it.
#include "model_file.hpp"
#include "render/native_format.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ww::convert {

// What a look depends on. Two materials with equal programs share one look; their colours are parameters.
struct Program {
    struct Step {
        Stage stage;
        std::uint8_t map = 0xFF, coordinate = 0xFF;     // Image and coordinate read, 0xFF none
        bool raster{};                                  // Reads colour channel 0 (else its raster colour is black)
        std::uint8_t konstColor{}, konstAlpha{};
        std::array<std::uint8_t, 4> texture{0, 1, 2, 3}, rasterPart{0, 1, 2, 3}; // Component swaps
        bool warped{};
    };
    std::vector<Step> steps;
    // Two images read at one coordinate, one for its colour and one for its alpha, are one image of the port:
    // the second map's alpha is put into the first map's image. Only where a program reads more than three.
    struct Merge { std::uint8_t color, alpha; };
    std::vector<Merge> merges;
    bool fixedColor{}, fixedAlpha{};                    // The raster value is the material colour itself
    bool alphaMatters = true;                           // Tested, or blended with
    bool fogged{};
    std::string key() const;                            // Equal for equal programs
};
Program programOf(const Material& m);
Program withoutLastStage(const Program& p);             // For the edge light of the toon materials
bool compares(const Program& p);                        // Has a step that is all or nothing

struct CompiledLook {
    native::Look look{};
    std::string problem;                                // Empty, or what could not be expressed
    unsigned effort{};                                  // Search steps, for the report
};
// What a material's images and colours hold. A look that cannot have every image goes without those that show least.
struct Contents {
    struct Image {
        std::array<std::uint8_t, 4> mean{128, 128, 128, 128}, spread{74, 74, 74, 74};
        bool detail{};                                  // The pattern of the surface itself: its loss shows more than its numbers say
    };
    std::array<Image, 8> image;                         // By map
    std::array<std::array<std::int16_t, 4>, 4> reg{};   // C0 to C2, and the result's
    std::array<std::array<std::uint8_t, 4>, 4> konst{};
    bool colored{};                                     // The game gives it other colours than these: the light of characters
};
CompiledLook compileLook(const Program& p, const Contents* holds = nullptr);
CompiledLook compileExactly(const Program& p);          // Nothing left out but the fog; else no stages
// In two passes: `rest`, and over it what one image adds to it (a rim of light) or takes from it (clouds, shadows).
// No stages: the program cannot be parted so. veil: it is blended by its alpha.
struct CompiledPair { CompiledLook rest, apart; std::uint8_t how{}; }; // Parting::How
CompiledPair compileInTwo(const Program& p, const Contents& holds, bool veil = false);

// ---- Checks: the source's integer arithmetic against the PICA's ----

struct Sample {                                         // One pixel's inputs
    std::array<std::array<std::uint8_t, 4>, 8> image{}; // By map and coordinate: see sampleIndex
    std::array<std::uint8_t, 4> raster{};
    std::uint8_t fog{};                                 // 0 none, 255 all
};
struct Colors {                                         // A material's colours
    std::array<std::array<std::int16_t, 4>, 4> reg{};
    std::array<std::array<std::uint8_t, 4>, 4> konst{};
    std::array<std::uint8_t, 4> material{}, ambient{}, fog{};
};
// The images a program reads, as pairs of map and coordinate in the order of first use.
std::vector<std::pair<std::uint8_t, std::uint8_t>> imagesOf(const Program& p);

std::array<int, 4> sourceColor(const Program& p, const Colors& c, const Sample& s);
std::array<int, 4> picaColor(const Program& p, const native::Look& look, const Colors& c, const Sample& s);

// Mean difference between the two over random colours and pixels, in steps of 255.
double lookError(const Program& p, const native::Look& look, int samples);
// How much a pixel changes, on average, when the images of `flat` are one constant each. Those of `apart` are so anyway.
using FlatImages = std::map<std::pair<std::uint8_t, std::uint8_t>, std::array<std::uint8_t, 2>>; // Map and coordinate: the parameters for its colour and its alpha
constexpr std::pair<std::uint8_t, std::uint8_t> kVertexAlpha{0xFE, 0xFE}; // As if it were an image, for the few programs that use it as a colour: none
double flatError(const Program& p, const Contents& holds, const FlatImages& flat, int samples, const FlatImages& apart = {});
// An image that can be drawn by itself over the rest: `rest` is the program without it, `alone` what it adds, multiplies or
// subtracts. The best come first. Over a veil an image can only multiply, and by its alpha: as much as there is of it.
struct Parting {
    enum How : std::uint8_t { Adds = 1, Multiplies = 2, Subtracts = 3 } how{};
    FlatImages rest;
    Program alone;
    FlatImages whole;                                   // Images it reads only for an alpha that is one everywhere
    double error{};                                     // Of a pixel, on average, in steps of 255
};
std::vector<Parting> partings(const Program& p, const Contents& holds, bool veil = false);

// The parameter table of a look for given colours. The console calls the same function (render/parameters.hpp).
std::array<std::uint8_t, native::P_Count> parametersOf(const native::Look& look, const Colors& c);

} // namespace ww::convert
