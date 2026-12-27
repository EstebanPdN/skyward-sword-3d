// Checks of the look compiler: the source's colour arithmetic and the PICA's, both in whole numbers, side by side.
#include "look.hpp"
#include "render/parameters.hpp"
#include "disc.hpp"
#include "source_files.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <random>
#include <sstream>

namespace ww::convert {

using namespace native;

std::vector<std::pair<std::uint8_t, std::uint8_t>> imagesOf(const Program& p) {
    std::vector<std::pair<std::uint8_t, std::uint8_t>> v;
    for (const Program::Step& s : p.steps)
        if (s.map != 0xFF && std::find(v.begin(), v.end(), std::pair{s.map, s.coordinate}) == v.end()) v.push_back({s.map, s.coordinate});
    return v;
}

// The source's combiner, as the GameCube computes it: inputs a, b, c of 8 bits, d of 11 with sign.
std::array<int, 4> sourceColor(const Program& p, const Colors& colors, const Sample& sample) {
    std::array<std::array<int, 4>, 4> reg{}; // Result, C0, C1, C2
    for (std::size_t c = 0; c < 4; ++c) {
        reg[0][c] = colors.reg[3][c];
        for (std::size_t r = 0; r < 3; ++r) reg[r + 1][c] = colors.reg[r][c];
    }
    const auto images = imagesOf(p);
    for (const Program::Step& s : p.steps) {
        const Stage& t = s.stage;
        std::array<int, 4> image{255, 255, 255, 255}, raster{};
        if (s.map != 0xFF) {
            const std::size_t n = std::size_t(std::find(images.begin(), images.end(), std::pair{s.map, s.coordinate}) - images.begin());
            for (std::size_t c = 0; c < 4; ++c) image[c] = sample.image[n][s.texture[c]];
        }
        if (s.raster)
            for (std::size_t c = 0; c < 4; ++c) raster[c] = sample.raster[s.rasterPart[c]];
        const auto konst = [&](unsigned k, std::size_t c) {
            static constexpr int part[8]{255, 223, 191, 159, 128, 96, 64, 32};
            if (k < 8) return part[k];
            if (k >= 12 && k < 16 && c < 3) return int(colors.konst[k - 12][c]);
            return int(colors.konst[(k - 16) & 3][(k - 16) >> 2 & 3]);
        };
        const auto colorInput = [&](unsigned n, std::size_t c) -> int {
            switch (n) {
            case 8: return image[c];
            case 9: return image[3];
            case 10: return raster[c];
            case 11: return raster[3];
            case 12: return 255;
            case 13: return 128;
            case 14: return konst(s.konstColor, c);
            case 15: return 0;
            default: return reg[n / 2][n & 1 ? 3 : c];
            }
        };
        const auto alphaInput = [&](unsigned n) -> int {
            switch (n) {
            case 4: return image[3];
            case 5: return raster[3];
            case 6: return konst(s.konstAlpha, 3);
            case 7: return 0;
            default: return reg[n][3];
            }
        };
        const auto combine = [&](int a, int b, int c, int d, unsigned op, unsigned bias, unsigned scale, bool clamp, int x, int y) {
            int r;
            a &= 255, b &= 255, c &= 255;
            if (op > 1) r = d + (x > y ? c : 0);
            else {
                const int w = c + (c >> 7), shift = scale == 1 ? 1 : scale == 2 ? 2 : 0;
                int m = (a * (256 - w) + b * w) << shift;
                m += scale == 3 ? 0 : op ? 127 : 128;
                m >>= 8;
                r = ((d + (bias == 1 ? 128 : bias == 2 ? -128 : 0)) << shift) + (op ? -m : m);
                if (scale == 3) r >>= 1;
            }
            return clamp ? std::clamp(r, 0, 255) : std::clamp(r, -1024, 1023);
        };
        std::array<int, 4> result{};
        const int redA = colorInput(t.color[0], 0) & 255, redB = colorInput(t.color[1], 0) & 255;
        for (std::size_t c = 0; c < 3; ++c)
            result[c] = combine(colorInput(t.color[0], c), colorInput(t.color[1], c), colorInput(t.color[2], c), colorInput(t.color[3], c),
                                t.colorOp, t.colorBias, t.colorScale, t.colorClamp, redA, redB);
        const bool own = t.alphaOp == 14;
        result[3] = combine(alphaInput(t.alpha[0]), alphaInput(t.alpha[1]), alphaInput(t.alpha[2]), alphaInput(t.alpha[3]), t.alphaOp, t.alphaBias, t.alphaScale, t.alphaClamp,
                            own ? alphaInput(t.alpha[0]) & 255 : redA, own ? alphaInput(t.alpha[1]) & 255 : redB);
        for (std::size_t c = 0; c < 3; ++c) reg[t.colorOut & 3][c] = result[c];
        reg[t.alphaOut & 3][3] = result[3];
    }
    std::array<int, 4> out{};
    const Stage& last = p.steps.back().stage;
    for (std::size_t c = 0; c < 3; ++c) out[c] = reg[last.colorOut & 3][c] & 255;
    out[3] = reg[last.alphaOut & 3][3] & 255;
    if (p.fogged)
        for (std::size_t c = 0; c < 3; ++c) out[c] = (out[c] * (255 - sample.fog) + colors.fog[c] * sample.fog + 127) / 255;
    return out;
}

std::array<std::uint8_t, P_Count> parametersOf(const Look& look, const Colors& c) {
    Registers r{};
    for (std::size_t i = 0; i < 4; ++i) {
        for (std::size_t n = 0; n < 3; ++n) r.color[n][i] = c.reg[n][i];
        for (std::size_t n = 0; n < 4; ++n) r.konst[n][i] = c.konst[n][i];
        r.fog[i] = c.fog[i], r.material[i] = c.material[i], r.ambient[i] = c.ambient[i];
    }
    std::uint8_t v[P_Count];
    native::parametersOf(look, r, v);
    return std::to_array(v);
}

// The PICA's combiners: 8 bits everywhere, a stage's result clamped before and after its scale.
std::array<int, 4> picaColor(const Program& p, const Look& look, const Colors& colors, const Sample& sample) {
    const auto v = parametersOf(look, colors);
    const auto images = imagesOf(p);
    std::array<int, 4> primary{}, previous{}, buffer{}, nextBuffer{};
    for (std::size_t c = 0; c < 4; ++c) {
        const int raster = look.flags & LookFogInPrimary && look.low[c] == P_Zero && look.high[c] == P_One && c == 3 ? sample.fog : sample.raster[look.select[c] & 3];
        primary[c] = (v[look.low[c]] * (255 - raster) + v[look.high[c]] * raster + 127) / 255;
        nextBuffer[c] = v[look.bufferColor[c]];
    }
    std::array<std::array<int, 4>, 3> unit{};
    for (std::size_t u = 0; u < 3; ++u) {
        if (look.unit[u] == U_FogRamp) unit[u] = {255, 255, 255, sample.fog};
        else if (look.unit[u] != U_None) {
            const std::pair<std::uint8_t, std::uint8_t> pair{std::uint8_t(look.unit[u] - U_Material), look.coordinate[u].source};
            const std::size_t n = std::size_t(std::find(images.begin(), images.end(), pair) - images.begin());
            for (std::size_t c = 0; c < 4; ++c) unit[u][c] = sample.image[n][c];
        }
    }
    for (std::size_t i = 0; i < look.stageCount; ++i) {
        const LookStage& s = look.stage[i];
        std::array<int, 4> constant{}, out{};
        for (std::size_t c = 0; c < 4; ++c) constant[c] = v[s.constant[c]];
        const auto from = [&](std::uint32_t code) -> const std::array<int, 4>& {
            switch (code) {
            case 0: return primary;
            case 3: case 4: case 5: return unit[code - 3];
            case 13: return buffer;
            case 14: return constant;
            case 15: return previous;
            default: std::fprintf(stderr, "bad combiner source %u\n", code); std::abort();
            }
        };
        const auto run = [&](std::uint32_t op, std::uint32_t scale, int x, int y, int z) {
            int r = 0;
            switch (op) {
            case 0: r = x; break;
            case 1: r = x * y / 255; break;
            case 2: r = std::min(255, x + y); break;
            case 3: r = std::clamp(x + y - 128, 0, 255); break;
            case 4: r = (x * z + y * (255 - z)) / 255; break;
            case 5: r = std::max(0, x - y); break;
            case 8: r = std::min(255, (x * y + 255 * z) / 255); break;
            case 9: r = std::min(255, x + y) * z / 255; break;
            default: std::abort();
            }
            return std::min(255, r << scale);
        };
        const auto pick = [&](bool alpha, unsigned k, std::size_t c) {
            const auto& value = from(s.source >> ((alpha ? 16 : 0) + 4 * k) & 15);
            const std::uint32_t code = s.operand >> ((alpha ? 12 : 0) + 4 * k) & 15;
            static constexpr int colorPart[7]{-1, 3, 0, -2, 1, -2, 2}, alphaPart[4]{3, 0, 1, 2};
            const int part = alpha ? alphaPart[code >> 1] : colorPart[code >> 1];
            const int x = value[part < 0 ? c : std::size_t(part)];
            return code & 1 ? 255 - x : x;
        };
        for (std::size_t c = 0; c < 3; ++c) out[c] = run(s.combiner & 15, s.scale & 3, pick(false, 0, c), pick(false, 1, c), pick(false, 2, c));
        out[3] = run(s.combiner >> 16 & 15, s.scale >> 16 & 3, pick(true, 0, 3), pick(true, 1, 3), pick(true, 2, 3));
        buffer = nextBuffer; // What a stage keeps is seen by the stage after the next
        for (std::size_t c = 0; c < 3; ++c)
            if (look.bufferUpdate >> i & 1) nextBuffer[c] = out[c];
        if (look.bufferUpdate >> (4 + i) & 1) nextBuffer[3] = out[3];
        previous = out;
    }
    return previous;
}

double lookError(const Program& p, const Look& look, int samples) {
    std::mt19937 random(7);
    double sum = 0;
    for (int n = 0; n < samples; ++n) {
        Colors c;
        for (auto& r : c.reg)
            for (auto& v : r) v = std::int16_t(random() & 255);
        for (auto& k : c.konst)
            for (auto& v : k) v = std::uint8_t(random());
        for (std::size_t i = 0; i < 4; ++i) c.material[i] = std::uint8_t(random()), c.fog[i] = std::uint8_t(random());
        Sample s;
        for (auto& i : s.image)
            for (auto& v : i) v = std::uint8_t(random());
        for (std::size_t i = 0; i < 4; ++i) s.raster[i] = (i == 3 ? p.fixedAlpha : p.fixedColor) ? c.material[i] : std::uint8_t(random());
        s.fog = look.flags & LookFogless ? std::uint8_t(0) : std::uint8_t(random());
        const auto a = sourceColor(p, c, s), b = picaColor(p, look, c, s);
        for (std::size_t i = 0; i < 4; ++i) sum += std::abs(a[i] - b[i]);
    }
    return sum / (4.0 * samples);
}

double flatError(const Program& p, const Contents& holds, const FlatImages& flat, int samples, const FlatImages& apart) {
    std::mt19937 random(7);
    const auto images = imagesOf(p);
    const auto byte = [&] { return int(random() & 255); };
    const auto level = [](std::uint8_t x) { return std::uint8_t(x == P_Zero ? 0 : x == P_One ? 255 : (x - P_Eighth) * 255 / 8); };
    long sum = 0;
    for (int n = 0; n < samples; ++n) {
        Colors c;
        c.reg = holds.reg, c.konst = holds.konst, c.material = {255, 255, 255, 255};
        if (n % 4 == 3) {                                // The game may change them. An alpha of 255 says "whole": it seldom does
            for (auto& r : c.reg) for (auto& v : r) v = std::int16_t(byte());
            for (auto& k : c.konst) for (std::size_t i = 0; i < 4; ++i) if (i < 3 || k[i] != 255) k[i] = std::uint8_t(byte());
        } else if (holds.colored)                        // These it always does: the light and the shade
            for (std::size_t i = 0; i < 3; ++i) c.reg[0][i] = std::int16_t(80 + byte() / 4), c.konst[0][i] = std::uint8_t(byte() / 3);
        Sample s;
        for (std::size_t i = 0; i < 4; ++i) // In half of them it is dark, or where it is added all would end at white
            s.raster[i] = std::uint8_t((i == 3 ? p.fixedAlpha : p.fixedColor) ? 255 : n & 4 && i < 3 ? byte() / 4 : 128 + byte() / 2);
        if (flat.contains(kVertexAlpha)) s.raster[3] = 0;
        Sample t = s;
        for (std::size_t i = 0; i < images.size(); ++i) {
            const Contents::Image& h = holds.image[images[i].first & 7];
            const int color = byte() + byte() - 255, alpha = byte() + byte() - 255; // Its deviation is 104
            const auto at = flat.find(images[i]), out = apart.find(images[i]);
            for (std::size_t k = 0; k < 4; ++k) {
                s.image[i][k] = out != apart.end() ? level(out->second[k == 3]) : std::uint8_t(std::clamp(h.mean[k] + h.spread[k] * (k == 3 ? alpha : color) / 104, 0, 255));
                t.image[i][k] = at != flat.end() ? level(at->second[k == 3]) : s.image[i][k];
            }
        }
        const auto a = sourceColor(p, c, s), b = sourceColor(p, c, t);
        for (std::size_t i = 0; i < 4; ++i)
            if (i < 3 || p.alphaMatters) sum += std::abs(a[i] - b[i]);
    }
    int details = 0, lost = 0;
    for (const auto& i : images)
        if (holds.image[i.first & 7].detail && !apart.contains(i)) ++details, lost += flat.contains(i);
    return double(sum) / samples * (lost ? 1 + 2.0 * lost / details : 1);
}

namespace {
// A factor of what an image adds: an input of a step (as on the disc), a constant's number or another image.
struct Factor { std::uint8_t input; std::uint8_t konst{}; std::uint8_t image{0xFF}; };
struct Trial { Colors colors; Sample sample; std::array<int, 4> whole; bool wild; };
int valueOf(const Factor& f, const Trial& t, std::size_t c) {
    switch (f.input) {
    case 2: case 4: case 6: return t.colors.reg[f.input / 2 - 1][c] & 255;
    case 3: case 5: case 7: return t.colors.reg[f.input / 2 - 1][3] & 255;
    case 8: return t.sample.image[f.image][c];
    case 9: return t.sample.image[f.image][3];
    case 10: return t.sample.raster[c];
    case 11: return t.sample.raster[3];
    case 14: return f.konst < 8 ? 256 - 32 * f.konst : f.konst < 16 ? t.colors.konst[f.konst - 12][c] : t.colors.konst[f.konst & 3][f.konst / 4 - 4];
    default: return 255;
    }
}
} // namespace

std::vector<Parting> partings(const Program& p, const Contents& holds, bool veil) {
    std::vector<Parting> found;
    const auto images = imagesOf(p);
    if (images.size() < 2 || images.size() > 8) return found;
    Program clear = p;
    clear.fogged = false;

    // Half of the pixels are what the material shows; in the others the game has changed its colours.
    std::vector<Trial> trials(64);
    std::mt19937 random(7);
    const auto byte = [&] { return int(random() & 255); };
    for (std::size_t n = 0; n < trials.size(); ++n) {
        Trial& t = trials[n];
        t.wild = n & 1;
        t.colors.reg = holds.reg, t.colors.konst = holds.konst;
        for (std::size_t r = 0; r < 4; ++r)
            for (std::size_t c = 0; c < 4; ++c) {
                if (t.wild || (holds.colored && r == 0 && c < 3)) t.colors.reg[r][c] = std::int16_t(byte() / 2), t.colors.konst[r][c] = std::uint8_t(byte() / 2); // Bright ones would all end at white
                t.colors.material[c] = std::uint8_t(t.wild ? byte() : 255);
            }
        for (std::size_t c = 0; c < 4; ++c) t.sample.raster[c] = (c == 3 ? p.fixedAlpha : p.fixedColor) ? t.colors.material[c] : std::uint8_t(t.wild ? byte() : n & 2 && c < 3 ? byte() / 4 : 128 + byte() / 2);
        for (std::size_t i = 0; i < images.size(); ++i) {
            const Contents::Image& h = holds.image[images[i].first & 7];
            const int color = byte() + byte() - 255, alpha = byte() + byte() - 255; // Its deviation is 104
            for (std::size_t k = 0; k < 4; ++k)
                t.sample.image[i][k] = std::uint8_t(t.wild ? byte() : std::clamp(h.mean[k] + h.spread[k] * (k == 3 ? alpha : color) / 104, 0, 255));
        }
        t.whole = sourceColor(clear, t.colors, t.sample);
    }

    // What the image may be multiplied by: only what the program reads.
    std::vector<Factor> factors{{12}};
    const auto may = [&](std::uint8_t input, std::uint8_t konst) {
        if (std::none_of(factors.begin(), factors.end(), [&](const Factor& f) { return f.input == input && f.konst == konst; })) factors.push_back({input, konst});
    };
    for (const Program::Step& s : p.steps) {
        for (const std::uint8_t c : s.stage.color) if ((c >= 2 && c <= 7) || (c >= 10 && c <= 11 && s.raster) || c == 14) may(c, c == 14 ? s.konstColor : 0);
        for (const std::uint8_t a : s.stage.alpha) if ((a >= 1 && a <= 3) || (a == 5 && s.raster) || a == 6) may(a == 6 ? 14 : a == 5 ? 11 : std::uint8_t(a * 2 + 1), a == 6 ? s.konstAlpha : 0);
    }
    std::erase_if(factors, [&](const Factor& f) { // A register the program itself has written holds another value by then
        return f.input >= 2 && f.input <= 7 && std::any_of(p.steps.begin(), p.steps.end(), [&](const Program::Step& s) { return (f.input & 1 ? s.stage.alphaOut : s.stage.colorOut) == f.input / 2; });
    });
    const std::size_t plain = factors.size();
    for (std::size_t x = 0; x < images.size(); ++x) {
        factors.resize(plain);
        for (std::size_t i = 0; i < images.size(); ++i)
            if (i != x) factors.push_back({8, 0, std::uint8_t(i)}), factors.push_back({9, 0, std::uint8_t(i)});
        const auto reads = std::find_if(p.steps.begin(), p.steps.end(), [&](const Program::Step& s) { return std::pair{s.map, s.coordinate} == images[x]; });
        const auto asks = [&](std::uint8_t input) { // Its colour (8) or its alpha (9), for a colour
            return std::any_of(p.steps.begin(), p.steps.end(), [&](const Program::Step& s) { return std::pair{s.map, s.coordinate} == images[x] && std::count(s.stage.color.begin(), s.stage.color.end(), input); });
        };
        for (const bool light : {false, true})
            for (const std::uint8_t alpha : {P_One, P_Zero}) {
                if (veil && !light) continue;
                std::vector<std::array<int, 4>> rest;
                bool sameAlpha = true;
                for (const Trial& t : trials) {
                    Sample s = t.sample;
                    s.image[x].fill(light ? 255 : 0);
                    s.image[x][3] = alpha == P_One ? 255 : 0;
                    rest.push_back(sourceColor(clear, t.colors, s));
                    sameAlpha &= !p.alphaMatters || std::abs(rest.back()[3] - t.whole[3]) <= 2;
                }
                if (!sameAlpha) continue;
                const auto errorOf = [&](const Factor* a, const Factor* b, bool byAlpha, int half, double most) {
                    double sum = 0;
                    for (std::size_t n = 0; n < trials.size() && sum < most * double(trials.size()) * 3 / 2; ++n) {
                        const Trial& t = trials[n];
                        for (std::size_t c = 0; c < 3; ++c) {
                            int v = t.sample.image[x][byAlpha ? 3 : c];
                            if (a) {
                                if (light) v = 255 - v;
                                v = v * valueOf(*a, t, c) / 255 * valueOf(*b, t, c) / 255 * half / 2;
                                v = light ? std::max(0, rest[n][c] - v) : std::min(255, rest[n][c] + v);
                            } else v = rest[n][c] * v / 255;
                            sum += std::abs(v - t.whole[c]) * (t.wild ? 0.5 : 1);
                        }
                    }
                    return sum * 2 / 3 / double(trials.size());
                };
                struct { double error{6}; const Factor *a{}, *b{}; bool byAlpha{}; int half{2}; } best;
                bool any = false;
                const auto consider = [&](const Factor* a, const Factor* b, bool byAlpha, int half, double cost) {
                    const double e = errorOf(a, b, byAlpha, half, best.error) + cost;
                    if (e < best.error) best = {e, a, b, byAlpha, half}, any = true;
                };
                for (const bool byAlpha : {false, true}) {
                    if (!asks(byAlpha ? 9 : 8)) continue;
                    if (light) consider(nullptr, nullptr, byAlpha, 2, 0);
                    for (std::size_t a = 0; a < factors.size() && !veil; ++a)
                        for (std::size_t b = a; b < factors.size(); ++b)
                            for (const int half : {2, 1, 4}) consider(&factors[a], &factors[b], byAlpha, half, 0.1 * ((a > 0) + (b > 0) + (half != 2)));
                }
                if (!any) continue;

                Parting q;
                q.how = !best.a ? Parting::Multiplies : light ? Parting::Subtracts : Parting::Adds;
                q.error = best.error;
                q.rest[images[x]] = {light ? P_One : P_Zero, alpha};
                q.alone.fogged = p.fogged, q.alone.fixedColor = p.fixedColor, q.alone.fixedAlpha = p.fixedAlpha, q.alone.alphaMatters = false;
                const std::uint8_t image = best.byAlpha ? 9 : 8;
                Program::Step s{};
                s.stage.colorClamp = s.stage.alphaClamp = 1;
                s.stage.alpha = {7, 7, 7, 7};
                s.map = images[x].first, s.coordinate = images[x].second, s.texture = reads->texture;
                if (q.how == Parting::Subtracts) s.stage.color = {12, 15, image, 15};
                else s.stage.color = {15, 15, 15, image};
                if (veil) { // From one to the image, by the alpha the program ends with
                    s.stage.color = {12, image, 1, 15};
                    for (Program::Step t : p.steps) t.stage.color = {15, 15, 15, 15}, t.stage.colorOut = 0, q.alone.steps.push_back(t);
                    for (const auto& i : images)
                        if (const Contents::Image& h = holds.image[i.first & 7]; i != images[x] && h.mean[3] == 255 && !h.spread[3]) q.whole[i] = {P_One, P_One};
                }
                q.alone.steps.push_back(s);
                std::vector<const Factor*> used;
                for (const Factor* f : {best.a, best.b}) if (f && f->input != 12) used.push_back(f);
                if (best.a && used.empty() && best.half != 2) used.push_back(&factors[0]);
                for (std::size_t n = 0; n < used.size(); ++n) {
                    const Factor& f = *used[n];
                    Program::Step m{};
                    m.stage.colorClamp = m.stage.alphaClamp = 1;
                    m.stage.color = {15, 0, f.input, 15}, m.stage.alpha = {7, 7, 7, 7};
                    m.raster = f.input == 10 || f.input == 11;
                    m.konstColor = f.konst;
                    if (f.image != 0xFF) {
                        m.map = images[f.image].first, m.coordinate = images[f.image].second;
                        m.texture = std::find_if(p.steps.begin(), p.steps.end(), [&](const Program::Step& o) { return std::pair{o.map, o.coordinate} == images[f.image]; })->texture;
                    }
                    if (n + 1 == used.size()) m.stage.colorScale = best.half == 4 ? 1 : best.half == 1 ? 3 : 0;
                    q.alone.steps.push_back(m);
                }
                found.push_back(std::move(q));
            }
    }
    std::stable_sort(found.begin(), found.end(), [](const Parting& a, const Parting& b) { return a.error < b.error; });
    return found;
}

namespace {

struct Row {
    std::size_t uses{};
    std::string example;
    Material material;
    Program program;
    CompiledLook result;
    double worst{}, average{};
};

std::string flagsText(const Look& l) {
    std::string s;
    if (l.flags & LookFogInPrimary) s += " vertex-fog";
    if (l.flags & LookAlphaDropped) s += " no-alpha";
    if (l.flags & LookFogless) s += " no-fog";
    if (l.flags & LookWarp) s += " warp";
    if (l.flags & LookApproximate) s += " approximate";
    return s;
}

} // namespace

std::string describeProgram(const Material& m);

// Compiles every different program of the disc and compares the result with the source on random pixels.
int checkLooks(const Disc& disc, const std::string& report) {
    std::map<std::string, Row> rows;
    std::mutex lock;
    eachFile(disc, [&](const SourceFile& f) {
        if (!isModel(f.data)) return;
        try {
            const Model m = readModel(f.data);
            for (const Material& t : m.materials) {
                const Program p = programOf(t);
                const std::string key = p.key();
                const std::lock_guard hold(lock);
                Row& r = rows[key];
                if (!r.uses++) {
                    r.example = f.path + " " + t.name;
                    r.material = t;
                    r.program = p;
                }
            }
        } catch (const FormatError&) {
        }
    });
    std::mt19937 random(1);
    std::map<int, std::pair<std::size_t, std::size_t>> stages;
    std::map<std::string, std::pair<std::size_t, std::size_t>> problems, flags, selects;
    std::size_t good = 0, goodUses = 0, uses = 0;
    std::vector<Row*> order;
    for (auto& [k, r] : rows) order.push_back(&r);
    std::sort(order.begin(), order.end(), [](const Row* a, const Row* b) { return a->uses != b->uses ? a->uses > b->uses : a->example < b->example; });
    for (Row* r : order) {
        uses += r->uses;
        r->result = compileLook(r->program);
        const Look& look = r->result.look;
        if (!r->result.problem.empty()) {
            auto& e = problems[r->result.problem];
            ++e.first;
            e.second += r->uses;
        }
        if (!look.stageCount) continue;
        auto& e = stages[look.stageCount];
        ++e.first;
        e.second += r->uses;
        auto& g = flags[flagsText(look)];
        ++g.first;
        g.second += r->uses;
        std::string select;
        for (std::size_t c = 0; c < 4; ++c) select += look.low[c] == look.high[c] ? '-' : c == 3 && look.flags & LookFogInPrimary && look.low[c] == P_Zero && look.high[c] == P_One ? 'f' : "rgba"[look.select[c] & 3];
        auto& h = selects[select];
        ++h.first;
        h.second += r->uses;
        double sum = 0;
        std::size_t count = 0;
        for (int n = 0; n < 2000; ++n) {
            Colors c;
            for (std::size_t i = 0; i < 4; ++i) {
                for (std::size_t j = 0; j < 4; ++j) {
                    c.reg[i][j] = r->material.registers[i].r, c.reg[i][1] = r->material.registers[i].g, c.reg[i][2] = r->material.registers[i].b, c.reg[i][3] = r->material.registers[i].a;
                    c.konst[i][0] = r->material.konst[i].r, c.konst[i][1] = r->material.konst[i].g, c.konst[i][2] = r->material.konst[i].b, c.konst[i][3] = r->material.konst[i].a;
                }
                c.fog[i] = std::uint8_t(random());
            }
            const Color8 m = r->material.materialColor[0];
            c.material = {m.r, m.g, m.b, m.a};
            Sample s;
            for (auto& i : s.image)
                for (auto& v : i) v = std::uint8_t(random());
            for (auto& v : s.raster) v = std::uint8_t(random());
            if (r->program.fixedColor) s.raster[0] = m.r, s.raster[1] = m.g, s.raster[2] = m.b;
            if (r->program.fixedAlpha) s.raster[3] = m.a;
            s.fog = look.flags & LookFogless ? std::uint8_t(0) : std::uint8_t(random());
            const auto a = sourceColor(r->program, c, s), b = picaColor(r->program, look, c, s);
            for (std::size_t i = 0; i < (look.flags & LookAlphaDropped ? 3u : 4u); ++i) {
                const int d = std::abs(a[i] - b[i]);
                r->worst = std::max(r->worst, double(d));
                sum += d;
                ++count;
            }
        }
        r->average = sum / double(count);
        if (r->average < 2.0) {
            ++good;
            goodUses += r->uses;
        }
    }
    std::printf("programs %zu, materials %zu; within 2 of 255 on average: %zu programs, %zu materials\n", rows.size(), uses, good, goodUses);
    for (const auto& [n, c] : stages) std::printf("  %d stages: %zu programs, %zu materials\n", n, c.first, c.second);
    for (const auto& [n, c] : flags) std::printf("  flags [%s]: %zu programs, %zu materials\n", n.c_str(), c.first, c.second);
    for (const auto& [n, c] : selects) std::printf("  vertex colour %s: %zu programs, %zu materials\n", n.c_str(), c.first, c.second);
    for (const auto& [n, c] : problems) std::printf("  problem: %s: %zu programs, %zu materials\n", n.c_str(), c.first, c.second);
    if (!report.empty())
        if (FILE* out = std::fopen(report.c_str(), "w")) {
            for (const Row* r : order)
                std::fprintf(out, "%6zu  stages %d  average %.2f worst %.0f  effort %u%s%s%s  %s   [%s]\n", r->uses, r->result.look.stageCount, r->average, r->worst, r->result.effort,
                             flagsText(r->result.look).c_str(), r->result.problem.empty() ? "" : "  PROBLEM ", r->result.problem.c_str(), describeProgram(r->material).c_str(), r->example.c_str());
            std::fclose(out);
        }
    return 0;
}

} // namespace ww::convert
