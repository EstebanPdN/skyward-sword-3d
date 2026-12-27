// Puts the PICA's data into a BRRES whose numbers are already little-endian. Looks, colours, meshes and images take the
// places of the Wii's lists, arrays and texels; what does not fit goes behind the file's end. Dictionaries, names and
// records stay where they are, so the game finds everything as before. Called from juego/datos/brres.py.
#include "brres_reader.hpp"
#include "native_image.hpp"
#include "native_model.hpp"
#include "../../juego/gpu/material.hpp"
#include "../../juego/nativo/include/port/modelo.hpp"
#include <cstdio>
#include <functional>
#include <set>
#include <sstream>

namespace ww::convert {
namespace {

using port::modelo::Aspecto;

// ---- Room in the file ----
class Room {
public:
    explicit Room(Bytes& file) : file_(file) {}
    void give(std::size_t from, std::size_t to) {
        if (to > file_.size() || from >= to) return;
        std::fill(file_.begin() + std::ptrdiff_t(from), file_.begin() + std::ptrdiff_t(to), std::uint8_t(0));
        free_.push_back({from, to});
    }
    void want(Bytes data, std::size_t align, std::function<void(std::size_t)> placed) { wanted_.push_back({std::move(data), align, std::move(placed)}); }
    // The largest first, each into the smallest gap that takes it.
    void place() {
        std::sort(free_.begin(), free_.end());
        std::vector<std::pair<std::size_t, std::size_t>> gaps;
        for (const auto& f : free_) {
            if (!gaps.empty() && f.first <= gaps.back().second) gaps.back().second = std::max(gaps.back().second, f.second);
            else gaps.push_back(f);
        }
        std::stable_sort(wanted_.begin(), wanted_.end(), [](const Wanted& a, const Wanted& b) { return a.data.size() > b.data.size(); });
        for (Wanted& w : wanted_) {
            std::size_t best = gaps.size(), at = 0;
            for (std::size_t i = 0; i < gaps.size(); ++i) {
                const std::size_t from = (gaps[i].first + w.align - 1) / w.align * w.align;
                if (from + w.data.size() > gaps[i].second) continue;
                if (best == gaps.size() || gaps[i].second - gaps[i].first < gaps[best].second - gaps[best].first) best = i, at = from;
            }
            if (best == gaps.size()) {
                file_.resize((file_.size() + w.align - 1) / w.align * w.align);
                at = file_.size();
                file_.resize(at + w.data.size());
            } else {
                const std::size_t end = gaps[best].second;
                gaps[best].second = at;
                if (at + w.data.size() < end) gaps.push_back({at + w.data.size(), end});
            }
            std::copy(w.data.begin(), w.data.end(), file_.begin() + std::ptrdiff_t(at));
            w.placed(at);
        }
        wanted_.clear();
    }
private:
    struct Wanted { Bytes data; std::size_t align; std::function<void(std::size_t)> placed; };
    Bytes& file_;
    std::vector<std::pair<std::size_t, std::size_t>> free_;
    std::vector<Wanted> wanted_;
};

template <class T> void put(Bytes& to, std::size_t at, const T& value) { std::memcpy(to.data() + at, &value, sizeof value); }
template <class T> void add(Bytes& to, const std::vector<T>& values) {
    const auto* p = reinterpret_cast<const std::uint8_t*>(values.data());
    to.insert(to.end(), p, p + values.size() * sizeof(T));
}

// ---- Looks: compiling one takes up to a second, and the disc repeats a few thousand. They are kept in a file. ----
class Looks {
public:
    // What does not fit is drawn in two passes or goes without something; what the images hold decides, so it is asked for
    // only then.
    aspectos::EnDos of(const aspectos::Registros& r, bool once, const std::function<Contents()>& contents, std::string& warning) {
        const std::uint64_t key = aspectos::clave(r) ^ 0x5556330000000000ULL; // Cache of three-UV models
        const Record* x = &solved(key, [&](std::string& why) { return aspectos::EnDos{aspectos::compila(r, why, nullptr, true, true), {}, 0}; });
        if (!x->look.resto.vale) {
            const Contents c = contents();
            x = &solved((key ^ mark(c)) + once, [&](std::string& why) {
                if (!once) {
                    const aspectos::EnDos two = aspectos::compilaEnDos(r, why, c);
                    if (two.modo && port::modelo::mide(two.encima) <= sizeof(port::modelo::Aparte::datos)) return two;
                    why.clear();
                }
                return aspectos::EnDos{aspectos::compila(r, why, &c, false, true), {}, 0};
            });
        }
        warning = x->warning;
        return x->look;
    }
private:
    struct Record { std::uint64_t key; aspectos::EnDos look; char warning[120]; };
    std::map<std::uint64_t, Record> known_;
    long read_{};                           // Records of the file seen so far
    const Record& solved(std::uint64_t key, const std::function<aspectos::EnDos(std::string&)>& solve) {
        auto at = known_.find(key);
        if (at == known_.end()) read(), at = known_.find(key); // Another process may have solved it meanwhile
        if (at != known_.end()) return at->second;
        Record x{};
        std::string warning;
        x.key = key, x.look = solve(warning);
        std::snprintf(x.warning, sizeof x.warning, "%s", warning.c_str());
        if (const char* path = std::getenv("SW_ASPECTOS")) { // One write: several processes add to it
            if (std::FILE* f = std::fopen(path, "ab")) { std::fwrite(&x, sizeof x, 1, f); std::fclose(f); }
        }
        return known_[key] = x;
    }
    static std::uint64_t mark(const Contents& c) {
        std::uint64_t h = 0xCBF29CE484222325u;
        const auto put = [&](unsigned v) { h = (h ^ v) * 0x100000001B3u; };
        for (const auto& i : c.image) { put(i.detail); for (unsigned k = 0; k < 4; ++k) put(i.mean[k] >> 3), put(i.spread[k] >> 3); }
        for (const auto& r : c.reg) for (const auto v : r) put(std::uint16_t(v));
        for (const auto& r : c.konst) for (const auto v : r) put(v);
        put(c.colored);
        return h;
    }
    void read() {
        const char* path = std::getenv("SW_ASPECTOS");
        std::FILE* f = path ? std::fopen(path, "rb") : nullptr;
        if (!f) return;
        std::fseek(f, read_ * long(sizeof(Record)), SEEK_SET);
        for (Record x; std::fread(&x, sizeof x, 1, f) == 1; ++read_) known_[x.key] = x;
        std::fclose(f);
    }
};
Looks gLooks;

struct TextureUse { bool ramp{}, plain{}, stepped{}; std::uint8_t cutout{}; };

// An image as on the disc. False: its palette is not in this file.
bool load(View v, const Entry& e, const std::string& palette, Image& i) {
    const std::size_t o = e.at;
    i.name = e.name;
    i.width = v.u16(o + 0x1C), i.height = v.u16(o + 0x1E), i.format = std::uint8_t(v.u32(o + 0x20));
    i.levels = std::uint8_t(std::max(1u, v.u32(o + 0x24)));
    std::size_t size = 0;
    for (std::uint8_t l = 0; l < i.levels; ++l) size += levelBytes(i.format, levelSize(i.width, l), levelSize(i.height, l));
    const View p = v.sub(o + v.u32(o + 0x10), size);
    i.pixels.assign(p.data, p.data + p.size);
    if (!usesPalette(i.format)) return true;
    for (const Entry& q : group(v, "Palettes")) {
        if (q.name != (palette.empty() ? e.name : palette)) continue;
        i.paletteFormat = std::uint8_t(v.u32(q.at + 0x18)), i.paletteEntries = v.u16(q.at + 0x1C);
        const View c = v.sub(q.at + v.u32(q.at + 0x10), std::size_t(i.paletteEntries) * 2);
        i.palette.assign(c.data, c.data + c.size);
        return true;
    }
    return false;
}

// Mean and deviation of an image of a file. False: it is not there.
bool measure(View v, const std::string& name, const std::string& palette, Contents::Image& to) {
    for (const Entry& e : group(v, "Textures")) {
        Image i;
        if (e.name != name || !load(v, e, palette, i)) continue;
        const Pixels all = decode(i);
        std::array<std::int64_t, 4> sum{}, squares{};
        for (const Color8& q : all.at) {
            const std::uint8_t part[4]{q.r, q.g, q.b, q.a};
            for (unsigned k = 0; k < 4; ++k) sum[k] += part[k], squares[k] += part[k] * part[k];
        }
        const auto count = std::int64_t(std::max<std::size_t>(1, all.at.size()));
        for (unsigned k = 0; k < 4; ++k) {
            const std::int64_t mean = sum[k] / count;
            to.mean[k] = std::uint8_t(mean);
            to.spread[k] = std::uint8_t(std::sqrt(double(std::max<std::int64_t>(0, squares[k] / count - mean * mean))));
        }
        return true;
    }
    return false;
}

// The file with the stage's own images, which its rooms and actors read too.
Bytes gStage;

class Converter {
public:
    Converter(View disc, Bytes& le, const std::set<std::string>& lightNames, const std::set<std::string>& keptNames, ConvertReport& to)
        : v(disc), out(le), lights(lightNames), kept(keptNames), report(to), room(le) {}
    void all() {
        const bool morphs = !group(v, "AnmShp").empty();
        if (morphs) report.count("files with shape animations");
        for (const Entry& e : group(v, "3DModels")) {
            tevUsed.clear();
            const bool bent = morphs || kept.contains(e.name) || targets(e.at);
            if (bent) report.note("a model that keeps its arrays", e.name);
            model(e, bent);
        }
        images();
        room.place();
        for (const auto& f : fixes) f();
        out.resize((out.size() + 31) / 32 * 32);
        put(out, 8, std::uint32_t(out.size()));
    }

private:
    View v;                                 // As on the disc
    Bytes& out;                             // The same places, little-endian
    const std::set<std::string>& lights;    // Names of the images the game paints its light maps into
    const std::set<std::string>& kept;      // Models whose vertices the game moves
    ConvertReport& report;
    Room room;
    std::map<std::string, TextureUse> uses; // By name
    std::map<std::string, std::set<std::string>> palettes; // Of an image with palette, by name

    // ---- Materials ----
    struct Done {
        aspectos::Aspecto a;
        bool lit{}, colored{}, normals{};
        std::uint8_t third = 0xFF;
    };

    // The registers of a material when it is drawn. What the game changes in it once it is loaded is done here.
    aspectos::Registros registers(std::size_t o, Registers& r, std::string& where) {
        const std::size_t lists = o + v.u32(o + 0x3C), tev = o + std::size_t(std::int32_t(v.u32(o + 0x28)));
        unsigned coordinates = v.u8(o + 0x14);
        const unsigned stages = v.u8(o + 0x16);
        r.run(v.sub(lists, 0x180));
        r.run(v.sub(tev + 0x20, 0x60 + 0x30 * ((stages + 1) / 2)));
        aspectos::Registros x{};
        for (unsigned k = 0; k < 32; ++k) x.etapa[k] = r.bp[0xC0 + k];
        for (unsigned k = 0; k < 8; ++k) x.orden[k] = r.bp[0x28 + k], x.konst[k] = r.bp[0xF6 + k];
        for (unsigned k = 0; k < 8; ++k) { const auto g = r.xf.find(0x1040 + k); x.coord[k] = g == r.xf.end() ? 5u << 7 : g->second; }
        for (unsigned c = 0; c < 2; ++c) for (unsigned a = 0; a < 2; ++a) x.canal[c + 2 * a] = v.u32(o + 0x3F0 + c * 0x14 + 12 + a * 4);

        // The light maps are placed by the normals (EGG::LightTextureManager::setupEnvmap) ...
        const std::uint32_t maps = v.u32(o + 0x2C);
        const auto field = [&](unsigned stage) { return x.orden[stage / 2] >> (stage & 1 ? 12 : 0); };
        std::vector<unsigned> layers;
        for (std::uint32_t i = 0; i < maps; ++i) {
            const std::size_t p = o + v.u32(o + 0x30) + i * 0x34;
            const std::string name = v.text(p + std::size_t(std::int32_t(v.u32(p))));
            if (name.starts_with("Lm")) layers.push_back(i);
            if (!lights.contains(name)) continue;
            int coordinate = -1;
            for (unsigned s = 0; s < stages; ++s)
                if (field(s) >> 6 & 1 && (field(s) & 7) == v.u32(p + 0x10)) coordinate = int(field(s) >> 3 & 7);
            if (coordinate < 0) { report.note("a light map no stage reads", where); continue; }
            x.coord[coordinate] = 1u << 1 | 1u << 2 | 1u << 7;
            const std::size_t effect = o + 0x1A8 + 0xA8 + 0x34 * std::size_t(coordinate);
            out[effect] = out[effect + 1] = 0xFF, out[effect + 2] = 1;
            report.count("light maps in materials");
        }
        // ... and several of them share one coordinate (EGG::G3DUtility::ApplyLightMat).
        if (coordinates >= maps && layers.size() > 1) {
            for (std::size_t n = layers.size() - 1; n > 0; --n) {
                const unsigned gone = layers[n];
                if (gone != coordinates - 1) continue;
                for (unsigned s = 0; s < stages; ++s)
                    if ((field(s) >> 3 & 7) == gone) {
                        const unsigned shift = (s & 1 ? 12 : 0) + 3;
                        x.orden[s / 2] = (x.orden[s / 2] & ~(7u << shift)) | layers[0] << shift;
                    }
                --coordinates;
                std::uint32_t flag;
                std::memcpy(&flag, out.data() + o + 0x1A8, 4);
                put(out, o + 0x1A8, flag & ~(15u << 4 * gone));
            }
            out[o + 0x14] = std::uint8_t(coordinates);
        }
        x.modo = coordinates | unsigned(v.u8(o + 0x15)) << 4 | (stages - 1) << 10 | unsigned(v.u8(o + 0x17)) << 16;
        x.alfa = r.bp[0xF3], x.mezcla = r.bp[0x41], x.z = r.bp[0x40];
        x.niebla = v.s8(o + 0x1E) >= 0 ? 2 : 0;
        return x;
    }

    // Places that no shape reads are the goals of shape animations (faces), which may come in another file.
    bool targets(std::size_t base) const {
        const auto part = [&](unsigned n) { const std::uint32_t o = v.u32(base + 0x10 + n * 4); return o ? dictionary(v, base + o) : std::vector<Entry>{}; };
        std::set<int> read;
        for (const Entry& s : part(10)) read.insert(v.s16(s.at + 0x48));
        return part(2).size() > read.size();
    }

    // A material that shows nothing but the picture behind it, bent by waves (the game's DummyWater). They move it by a
    // pixel or two of 456 lines: on a screen of 240 nobody sees it, so it is not drawn and the picture is not copied.
    bool onlyThePicture(std::size_t o, const Registers& r, unsigned stages) const {
        std::uint32_t picture = 8;
        for (std::uint32_t i = 0; i < v.u32(o + 0x2C); ++i) {
            const std::size_t p = o + v.u32(o + 0x30) + i * 0x34;
            if (v.text(p + std::size_t(std::int32_t(v.u32(p)))) == "DummyWater") picture = v.u32(p + 0x10);
        }
        if (picture > 7) return false;
        for (unsigned s = 0; s < stages; ++s) {
            const std::uint32_t order = r.bp[0x28 + s / 2] >> (s & 1 ? 12 : 0), color = r.bp[0xC0 + s * 2];
            if (!(order >> 6 & 1) || (order & 7) != picture || color >> 16 & 0x37) return false; // Another image, or a sum that is no mean
            for (unsigned k = 0; k < 16; k += 4)
                if (const unsigned in = color >> k & 15; in != 0 && in != 8 && in != 11 && in != 12 && in != 15) return false; // Before, image, vertex alpha, 1, 0
        }
        return true;
    }

    // What the images and colours of a material hold: mean and deviation. The light maps are painted by the game; those
    // that are added are dark but for a rim.
    Contents contents(const Entry& e, const Registers& r, const aspectos::Registros& x) {
        const std::size_t o = e.at;
        Contents c;
        for (std::uint32_t n = 0; n < v.u32(o + 0x2C); ++n) {
            const std::size_t p = o + v.u32(o + 0x30) + n * 0x34;
            const std::string name = v.text(p + std::size_t(std::int32_t(v.u32(p)))), palette = v.u32(p + 4) ? v.text(p + std::size_t(std::int32_t(v.u32(p + 4)))) : "";
            const auto [at, fresh] = held_.emplace(name + '\n' + palette, Contents::Image{});
            if (lights.contains(name) && !name.starts_with("LmBG")) c.colored = true;
            if (fresh && name == "SSS") at->second = {{120, 110, 110, 255}, {60, 60, 60, 0}}; // The game paints it: the light on the skin (dMdlCapTexture_c)
            else if (fresh && lights.contains(name)) { // Measured in twelve scenes of the port
                if (name.find("Add") != name.npos) at->second = {{25, 25, 25, 255}, {30, 30, 30, 0}};
                else if (name.starts_with("LmBG")) at->second = {{120, 112, 120, 255}, {40, 40, 40, 0}};
                else at->second = {{160, 145, 130, 255}, {65, 65, 65, 0}};
            } else if (fresh && !measure(v, name, palette, at->second) && !gStage.empty()) measure(View(gStage.data(), gStage.size()), name, palette, at->second);
            Contents::Image& i = c.image[v.u32(p + 0x10) & 7];
            i = at->second;
            i.detail = name == "LmChaSkin"; // A character without its light and shade is flat
            for (unsigned s = 0; s < aspectos::etapas(x); ++s) { // Read at the first coordinates of the vertices
                const std::uint32_t f = x.orden[s / 2] >> (s & 1 ? 12 : 0);
                i.detail |= f >> 6 & 1 && (f & 7) == (v.u32(p + 0x10) & 7) && (x.coord[f >> 3 & 7] >> 7 & 31) == 5;
            }
        }
        const auto eleven = [](std::uint32_t w) { return std::int16_t(std::int32_t(w << 21) >> 21); };
        for (unsigned k = 0; k < 4; ++k) {
            const auto& w = r.color[(k + 1) & 3];
            c.reg[k] = {eleven(w[0]), eleven(w[1] >> 12), eleven(w[1]), eleven(w[0] >> 12)};
            const auto& q = r.konst[k];
            c.konst[k] = {std::uint8_t(q[0]), std::uint8_t(q[1] >> 12), std::uint8_t(q[1]), std::uint8_t(q[0] >> 12)};
        }
        animated(e.name, c);
        return c;
    }
    // The colours that an animation of the file moves, in the middle of their way: they are seldom those of the material.
    void animated(const std::string& material, Contents& c) const {
        for (const Entry& a : group(v, "AnmClr"))
            for (const Entry& m : dictionary(v, a.at + v.u32(a.at + 0x10))) {
                if (m.name != material) continue;
                std::size_t at = m.at + 8;
                for (unsigned k = 0; k < 11; ++k) { // Four of the channels, C0 to C2 and K0 to K3
                    const unsigned how = v.u32(m.at + 4) >> 2 * k & 3, count = how & 2 ? 1 : v.u16(a.at + 0x20) + 1;
                    if (!(how & 1)) continue;
                    const std::uint32_t stays = v.u32(at); // The bits of the material's own colour that do
                    const std::size_t from = at + 4 + (how & 2 ? 0 : v.u32(at + 4));
                    at += 8;
                    for (unsigned j = 0; k >= 4 && j < 4; ++j) {
                        if (stays >> (24 - 8 * j) & 255) continue;
                        unsigned sum = 0;
                        for (unsigned i = 0; i < count; ++i) sum += v.u8(from + 4 * i + j);
                        if (k < 7) c.reg[k - 4][j] = std::int16_t(sum / count);
                        else c.konst[k - 7][j] = std::uint8_t(sum / count);
                    }
                }
                return;
            }
    }
    std::map<std::string, Contents::Image> held_;

    std::map<std::size_t, std::string> tevUsed; // The look that took the place of a list
    Done material(std::size_t base, const Entry& e, const std::string& model) {
        const std::size_t o = e.at;
        std::string where = model + " " + e.name, warning;
        Registers r;
        const aspectos::Registros x = registers(o, r, where);
        Done d;
        // A second pass finds the pixels of the first by their depth. Of those that are blended, only the common way.
        const bool once = !(x.z >> 4 & 1) || x.mezcla >> 11 & 1 || (x.mezcla & 1 && (x.mezcla >> 5 & 63) != (4 << 3 | 5));
        const aspectos::EnDos looks = gLooks.of(x, once, [&] { return contents(e, r, x); }, warning);
        d.a = looks.resto;
        if (d.a.look.coordinate[2].generator == native::Generator::Texture2) {
            d.third = std::uint8_t(((x.coord[d.a.look.coordinate[2].matrix & 7] >> 7) & 31) - 5);
            report.count("materials with three vertex UV pairs");
        }
        report.count("materials");
        for (std::size_t at = 0; at < warning.size();) { // Several, each ends with a semicolon
            const std::size_t end = std::min(warning.find("; ", at), warning.size());
            report.note("look: " + warning.substr(at, end - at), where);
            at = end + 2;
        }
        if (!d.a.vale) report.note("no look: " + where, where);
        if (onlyThePicture(o, r, aspectos::etapas(x))) d.a.vale = 0, report.count("shapes of the bent picture alone, not drawn");
        if (v.u8(o + 0x17)) report.note("bends a coordinate", where);
        if (v.u32(o + 0x34)) report.note("fur", where);
        const std::uint32_t light = x.canal[d.a.canal] | x.canal[2 + d.a.canal];
        d.lit = light & 2, d.colored = light & 0x41, d.normals = d.lit;

        Aspecto a{};
        a.marca = port::modelo::kMarca;
        a.look = d.a.look, a.vale = d.a.vale, a.canal = d.a.canal, a.niebla = (x.niebla & 7) != 0;
        if (looks.modo) a.aparte.modo = looks.modo, port::modelo::cierra(a.aparte, looks.encima), report.count("materials in two passes");
        for (const native::Look* l : {&std::as_const(a.look), looks.modo ? &looks.encima : nullptr})
            for (unsigned u = 0; l && u < 3; ++u) {
                if (l->unit[u] >= native::U_Material + 8) continue;
                const auto g = l->coordinate[u].generator;
                if (g == native::Generator::Normal || g == native::Generator::Position) d.normals = true, a.normales = 1;
                if (g == native::Generator::Light) d.normals = true;
            }
        std::fill(&a.orden[0][0], &a.orden[0][0] + sizeof a.orden, std::uint8_t(0xFF));
        for (unsigned s = 0; s < aspectos::etapas(x); ++s) {
            const std::uint32_t f = x.orden[s / 2] >> (s & 1 ? 12 : 0);
            if (f >> 6 & 1) a.orden[s][0] = std::uint8_t(f >> 3 & 7), a.orden[s][1] = std::uint8_t(f & 7);
        }

        // The look takes the place of the stages' list. Materials share these lists; one with another look gets its own.
        const std::size_t tev = o + std::size_t(std::int32_t(v.u32(o + 0x28)));
        Bytes bytes(0x1E0);
        std::memcpy(bytes.data(), &a, sizeof a);
        const std::string content(bytes.begin(), bytes.end());
        const auto [used, fresh] = tevUsed.emplace(tev, content);
        if (fresh) std::copy(bytes.begin(), bytes.end(), out.begin() + std::ptrdiff_t(tev) + 0x20);
        else if (used->second != content) {
            const auto [other, first] = own_[tev].emplace(content, std::vector<std::size_t>{});
            other->second.push_back(o);
            if (first) {
                Bytes record(out.begin() + std::ptrdiff_t(tev), out.begin() + std::ptrdiff_t(tev) + 0x20);
                record.insert(record.end(), bytes.begin(), bytes.end());
                report.count("looks beside their list");
                room.want(std::move(record), 32, [this, base, places = &other->second](std::size_t at) {
                    put(out, at + 4, std::int32_t(base) - std::int32_t(at));
                    for (const std::size_t m : *places) put(out, m + 0x28, std::int32_t(at) - std::int32_t(m));
                });
            }
        }

        // What becomes of the pixels, and the colours.
        const std::size_t lists = o + v.u32(o + 0x3C);
        port::modelo::Pixel p{};
        p.z = std::uint8_t(x.z & 31);
        const unsigned kind = x.mezcla >> 11 & 1 ? 3 : x.mezcla & 1 ? 1 : x.mezcla >> 1 & 1 ? 2 : 0;
        p.mezcla = std::uint8_t(kind | (x.mezcla >> 8 & 7) << 2 | (x.mezcla >> 5 & 7) << 5);
        p.logica = std::uint8_t(x.mezcla >> 12 & 15);
        p.compara = std::uint8_t(x.alfa >> 16 & 255);
        p.referencia[0] = std::uint8_t(x.alfa), p.referencia[1] = std::uint8_t(x.alfa >> 8);
        p.alfaPuesta = r.bp[0x42] >> 8 & 1, p.alfa = std::uint8_t(r.bp[0x42]);
        std::uint8_t channel;
        p.estado = nativePixels(aspectos::materialDe(x, channel), where, report);
        port::modelo::rehaz(p);
        port::modelo::Colores c{};
        c.marca = port::modelo::kMarca;
        const auto eleven = [](std::uint32_t w) { return std::int16_t(std::int32_t(w << 21) >> 21); };
        for (unsigned k = 0; k < 3; ++k) {
            const auto& w = r.color[k + 1];
            c.color[k][0] = eleven(w[0]), c.color[k][1] = eleven(w[1] >> 12), c.color[k][2] = eleven(w[1]), c.color[k][3] = eleven(w[0] >> 12);
            if (v.u8(lists + 0x20 + k * 20)) c.hayColor |= std::uint8_t(1u << k);
        }
        for (unsigned k = 0; k < 4; ++k) {
            const auto& w = r.konst[k];
            c.konst[k][0] = std::uint8_t(w[0]), c.konst[k][1] = std::uint8_t(w[1] >> 12), c.konst[k][2] = std::uint8_t(w[1]), c.konst[k][3] = std::uint8_t(w[0] >> 12);
            if (v.u8(lists + 0x60 + k * 10)) c.hayKonst |= std::uint8_t(1u << k);
        }
        std::fill_n(out.begin() + std::ptrdiff_t(lists), 0x180, std::uint8_t(0));
        put(out, lists, p);
        put(out, lists + 0x20, c);
        // The two colour channels: the PICA's bits. Which lights is the light set's business.
        for (unsigned k = 0; k < 2; ++k) for (unsigned part = 0; part < 2; ++part) {
            const std::uint32_t w = x.canal[k + 2 * part];
            put(out, o + 0x3F0 + k * 0x14 + 12 + part * 4, port::modelo::canalDe(w));
        }

        const std::uint32_t maps = v.u32(o + 0x2C);
        for (std::uint32_t i = 0; i < maps; ++i) {
            const std::size_t q = o + v.u32(o + 0x30) + i * 0x34;
            const std::string name = v.text(q + std::size_t(std::int32_t(v.u32(q))));
            if (const std::uint32_t t = v.u32(q + 4)) palettes[name].insert(v.text(q + std::size_t(std::int32_t(t))));
            for (const native::Look* l : {&std::as_const(a.look), looks.modo ? &looks.encima : nullptr})
                for (unsigned u = 0; l && u < 3; ++u) {
                    if (l->unit[u] != v.u32(q + 0x10)) continue;
                    TextureUse& t = uses[name];
                    (l->coordinate[u].generator == native::Generator::Light ? t.ramp : t.plain) = true;
                    if ((x.alfa >> 16 & 7) == 6 || (x.alfa >> 16 & 7) == 4) t.cutout = std::max(t.cutout, std::uint8_t(x.alfa));
                }
        }
        return d;
    }
    std::map<std::size_t, std::map<std::string, std::vector<std::size_t>>> own_;

    // ---- Shapes ----
    void model(const Entry& e, bool bent) {
        BrresModel x;
        x.name = e.name;
        const TexturePlaces none;
        Reader r{v, e.at, none, x, x.model, {}, {}, {}, {}};
        r.joints();
        r.hierarchy();
        r.materials();
        std::vector<Done> done;
        for (const Entry& m : r.part(8)) done.push_back(material(e.at, m, e.name));

        const std::vector<Entry> shapes = r.part(10);
        r.choice.assign(shapes.size(), {0xFF, {0xFF, 0xFF, 0xFF}, false});
        std::vector<int> owner(shapes.size(), -1);
        std::size_t current = 0;
        for (const Node& n : x.model.nodes) {
            if (n.type == 0x11) current = n.value;
            if (n.type != 0x12 || n.value >= shapes.size() || current >= done.size()) continue;
            const Done& d = done[current];
            ShapeChoice& c = r.choice[n.value];
            const ShapeChoice mine{std::uint8_t(d.colored ? d.a.canal : 0xFF), {d.a.fuente[0], d.a.fuente[1], d.third}, d.normals};
            if (owner[n.value] >= 0 && owner[n.value] != int(current)) {
                if (c.set != mine.set || (c.color != mine.color && c.color != 0xFF && mine.color != 0xFF)) report.note("a shape whose two materials read other values", e.name);
                c.normal |= mine.normal;
                if (c.color == 0xFF) c.color = mine.color;
            } else c = mine;
            owner[n.value] = int(current);
        }
        r.shapes();
        ModelOptions options;
        options.keepArrays = bent, options.ownMatrices = true;
        auto mesh = std::make_shared<MeshOut>(nativeMeshes(x.model, options, e.name, report));

        // The records of all shapes, in one piece.
        native::Model h{};
        h.magic = native::kModelMagic, h.version = native::kVersion;
        h.shapeCount = std::uint16_t(mesh->shapes.size());
        Bytes block(sizeof h);
        const auto append = [&](const auto& values) { block.resize((block.size() + 3) / 4 * 4); const auto at = std::uint32_t(block.size()); add(block, values); return at; };
        h.shapes = append(mesh->shapes);
        h.groups = append(mesh->groups);
        h.clusters = append(mesh->clusters);
        h.matrixTable = append(mesh->matrixTable);
        h.size = std::uint32_t(block.size());
        put(block, 0, h);
        const auto where = std::make_shared<std::size_t>(0);
        const std::uint32_t records = h.shapes;
        const auto fix = std::make_shared<std::vector<std::function<void()>>>();
        const std::size_t base = e.at;
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            const std::size_t tag = shapes[i].at + 0x24, list = tag + v.u32(tag + 8);
            room.give(list, list + v.u32(tag));
            const auto part = [&](Bytes data, std::size_t field) {
                if (data.empty()) return;
                room.want(std::move(data), 16, [this, fix, where, records, i, field](std::size_t at) {
                    fix->push_back([this, where, records, i, field, at] { put(out, *where + records + i * sizeof(native::Shape) + field, std::uint32_t(at - *where)); });
                });
            };
            part(std::move(mesh->vertices[i]), offsetof(native::Shape, vertices));
            Bytes indices;
            add(indices, mesh->indices[i]);
            part(std::move(indices), offsetof(native::Shape, indices));
            if (bent) { // Numbers in the shape's own arrays
                for (native::SourceIndex& k : mesh->sources[i]) k.position = std::uint16_t(k.position - r.firsts[i][0]), k.normal = std::uint16_t(k.normal - r.firsts[i][1]);
                Bytes s;
                add(s, mesh->sources[i]);
                part(std::move(s), offsetof(native::Shape, sources));
            }
            put(out, tag, port::modelo::kMarca);
            put(out, tag + 4, std::uint32_t(i));
            fix->push_back([this, where, tag] { put(out, tag + 8, std::int32_t(*where) - std::int32_t(tag)); });
        }
        room.want(std::move(block), 16, [where](std::size_t at) { *where = at; });
        fixes.push_back([fix] { for (const auto& f : *fix) f(); });
        if (!bent)
            for (const unsigned part : {2u, 3u, 4u, 5u})
                for (const Entry& a : r.part(part)) {
                    room.give(a.at + v.u32(a.at + 8), a.at + v.u32(a.at));
                    put(out, a.at, v.u32(a.at + 8)); // Its size: ScnMdl copies it
                }
        (void)base;
        report.count("models");
    }
    std::vector<std::function<void()>> fixes;

    // ---- Images ----
    void images() {
        for (const Entry& e : group(v, "Textures")) {
            const std::size_t o = e.at;
            const TextureUse t = uses.contains(e.name) ? uses.at(e.name) : TextureUse{};
            const auto& names = palettes[e.name];
            const std::string which = names.empty() ? e.name : *names.begin();
            Image i;
            const bool whole = load(v, e, which, i);
            if (usesPalette(i.format)) report.note(names.size() > 1 ? "an image with several palettes" : "an image with a palette", e.name + " " + which);
            if (!whole) { report.note("a palette that is not in the file", e.name + " " + which); continue; }
            i.minLod = v.f32(o + 0x28), i.maxLod = v.f32(o + 0x2C);
            i.wrapS = i.wrapT = std::has_single_bit(unsigned(i.width)) && std::has_single_bit(unsigned(i.height)) ? 1 : 0;
            i.magFilter = 1, i.minFilter = i.levels > 1 ? 5 : 1;
            i.alphaKind = 1;
            const std::size_t texels = o + v.u32(o + 0x10), size = i.pixels.size();
            ImageUse use;
            use.close = true;
            use.levels = i.levels > 1 || (t.plain && !t.ramp && i.width >= 32 && i.height >= 32);
            use.cutout = i.levels == 1 && use.levels ? t.cutout : 0;
            if (use.levels && i.levels == 1) i.minFilter = 5; // Levels the disc does not have: nearer ones for what is far
            const auto n = nativeImage(i, use);
            native::Image header = n->header;
            header.reserved1 = port::modelo::kImagen;
            room.give(texels, o + v.u32(o + 4));
            Bytes record(sizeof header);
            put(record, 0, header);
            const auto at = std::make_shared<std::size_t>(0);
            const auto pixels = std::make_shared<std::size_t>(0);
            room.want(n->pixels, native::kGpuAlign, [pixels](std::size_t x) { *pixels = x; });
            room.want(std::move(record), 4, [at](std::size_t x) { *at = x; });
            fixes.push_back([this, o, at, pixels] {
                put(out, *at + offsetof(native::Image, data), std::int32_t(*pixels) - std::int32_t(*at));
                put(out, o + 0x10, std::uint32_t(*at - o));
            });
            report.count("images");
            report.count("image bytes of the disc", size);
            report.count("image bytes", n->pixels.size());
        }
        for (const Entry& e : group(v, "Palettes")) room.give(e.at + v.u32(e.at + 0x10), e.at + v.u32(e.at + 4));
    }
};

std::set<std::string> lines(const char* text) {
    std::set<std::string> all;
    std::istringstream in(text ? text : "");
    for (std::string s; std::getline(in, s);) if (!s.empty()) all.insert(s);
    return all;
}
ConvertReport gReport;

} // namespace
} // namespace ww::convert

#pragma GCC visibility push(default)
extern "C" {
// disc: the file as on the disc; le: the same with its numbers turned round, with room for `room` bytes. Returns the
// file's new size, or -1 with the reason in `text`.
long brres_nativo(const std::uint8_t* disc, long size, std::uint8_t* le, long room, const char* lights, const char* kept, char* text, long textRoom) {
    using namespace ww::convert;
    try {
        static const std::set<std::string> lightNames = lines(lights);
        const std::set<std::string> keptNames = lines(kept);
        Bytes out(le, le + size);
        Converter c(View(disc, std::size_t(size)), out, lightNames, keptNames, gReport);
        c.all();
        if (long(out.size()) > room) throw FormatError("no room for " + std::to_string(out.size()) + " bytes");
        std::copy(out.begin(), out.end(), le);
        return long(out.size());
    } catch (const std::exception& e) {
        std::snprintf(text, std::size_t(textRoom), "%s", e.what());
        return -1;
    }
}
// The file with the images of the stage that comes next (nothing: none). Its rooms and actors read them.
void brres_escenario(const std::uint8_t* disc, long size) { ww::convert::gStage.assign(disc, disc + size); }
void brres_informe() { ww::convert::gReport.print(); std::fflush(stdout); }
}
#pragma GCC visibility pop
