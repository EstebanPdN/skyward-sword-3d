#pragma once
// Reads a model of a BRRES (MDL0) into the plain values of model_file.hpp. Inside brres_file.cpp and brres_native.cpp only.
#include "brres_file.hpp"
#include "image.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <tuple>

namespace ww::convert {
namespace {

struct Entry { std::string name; std::size_t at; };
std::vector<Entry> dictionary(View v, std::size_t o) { // Entries in the order of their numbers
    std::vector<Entry> out;
    const std::uint32_t count = v.u32(o + 4);
    for (std::uint32_t i = 1; i <= count; ++i) {
        const std::size_t e = o + 8 + std::size_t(i) * 16;
        const std::uint32_t name = v.u32(e + 8), data = v.u32(e + 12);
        out.push_back({name ? v.text(o + name) : "", o + data});
    }
    return out;
}
std::vector<Entry> group(View brres, const char* prefix) {
    if (!brres.starts("bres")) throw FormatError("no BRRES");
    for (const Entry& g : dictionary(brres, brres.u16(12) + 8u))
        if (g.name.starts_with(prefix)) return dictionary(brres, g.at);
    return {};
}

void put32(Bytes& b, float f) {
    const auto v = std::bit_cast<std::uint32_t>(f);
    for (int s = 24; s >= 0; s -= 8) b.push_back(std::uint8_t(v >> s));
}
float component(View v, std::size_t o, std::uint32_t kind, unsigned fraction) {
    const float k = 1.f / float(1u << fraction);
    switch (kind) {
    case src::U8: return float(v.u8(o)) * k;
    case src::S8: return float(v.s8(o)) * k;
    case src::U16: return float(v.u16(o)) * k;
    case src::S16: return float(v.s16(o)) * k;
    case src::F32: return v.f32(o);
    default: throw FormatError("unknown vertex number type");
    }
}
unsigned bytesOf(std::uint32_t kind) { return kind < 2 ? 1 : kind < 4 ? 2 : 4; }

// GPU registers a display list writes.
struct Registers {
    std::array<std::uint32_t, 256> bp{};
    std::array<std::array<std::uint32_t, 2>, 4> konst{}, color{}; // RA and BG halves; colour 0 is the last stage's result
    std::array<std::uint32_t, 256> cp{};
    std::map<std::uint32_t, std::uint32_t> xf;
    void run(View list) {
        std::uint32_t mask = 0xFFFFFF;
        std::size_t at = 0;
        while (at < list.size) {
            const std::uint8_t op = list.u8(at++);
            if (op == 0) continue;
            if (op == 0x61) {
                const std::uint8_t reg = list.u8(at);
                const std::uint32_t value = list.u32(at) & 0xFFFFFF;
                at += 4;
                if (reg == 0xFE) { mask = value; continue; }
                if (reg >= 0xE0 && reg < 0xE8) (value >> 23 & 1 ? konst : color)[(reg - 0xE0u) / 2][reg & 1] = value;
                else bp[reg] = (bp[reg] & ~mask) | (value & mask);
                mask = 0xFFFFFF;
            } else if (op == 0x08) {
                cp[list.u8(at)] = list.u32(at + 1);
                at += 5;
            } else if (op == 0x10) {
                const std::uint32_t head = list.u32(at);
                at += 4;
                for (std::uint32_t i = 0; i <= head >> 16; ++i, at += 4) xf[(head & 0xFFFF) + i] = list.u32(at);
            } else throw FormatError("a material's list holds something else than registers");
        }
    }
};

// Which of a shape's values its material reads. The others are left out of its mesh.
struct ShapeChoice {
    std::uint8_t color = 0;                         // Colour array, 0xFF none
    std::array<std::uint8_t, 3> set{0, 1, 0xFF};   // Source arrays for the three texture units
    bool normal = true;
};

struct Reader {
    View v;                 // The BRRES
    std::size_t base;       // Of the MDL0
    const TexturePlaces& textures;
    BrresModel& out;
    Model& m;
    std::map<std::tuple<std::string, unsigned, unsigned, unsigned, unsigned>, std::uint16_t> images;

    std::vector<Entry> part(unsigned n) const {
        const std::uint32_t o = v.u32(base + 0x10 + n * 4);
        return o ? dictionary(v, base + o) : std::vector<Entry>{};
    }

    // Every array of a kind behind each other, as floats; returns where each one starts.
    struct Joined { std::vector<std::uint32_t> first; Bytes bytes; };
    Joined join(unsigned number, unsigned want, bool colors) {
        Joined j;
        std::uint32_t at = 0;
        for (const Entry& e : part(number)) {
            j.first.push_back(at);
            const std::size_t data = e.at + v.u32(e.at + 8);
            const std::uint32_t parts = v.u32(e.at + 0x14), kind = v.u32(e.at + 0x18);
            const unsigned count = v.u16(e.at + 0x1E);
            if (colors) {
                const unsigned stride = v.u8(e.at + 0x1C);
                for (unsigned i = 0; i < count; ++i) {
                    const std::size_t o = data + std::size_t(i) * stride;
                    std::uint8_t c[4]{255, 255, 255, 255};
                    switch (kind) {
                    case src::RGB565: { const unsigned x = v.u16(o); c[0] = std::uint8_t((x >> 11) * 255 / 31), c[1] = std::uint8_t((x >> 5 & 63) * 255 / 63), c[2] = std::uint8_t((x & 31) * 255 / 31); break; }
                    case src::RGB8: case src::RGBX8: for (unsigned k = 0; k < 3; ++k) c[k] = v.u8(o + k); break;
                    case src::RGBA4: { const unsigned x = v.u16(o); for (unsigned k = 0; k < 4; ++k) c[k] = std::uint8_t((x >> (12 - 4 * k) & 15) * 17); break; }
                    case src::RGBA6: { const unsigned x = unsigned(v.u8(o)) << 16 | v.u16(o + 1); for (unsigned k = 0; k < 4; ++k) c[k] = std::uint8_t((x >> (18 - 6 * k) & 63) * 255 / 63); break; }
                    default: for (unsigned k = 0; k < 4; ++k) c[k] = v.u8(o + k); break;
                    }
                    j.bytes.insert(j.bytes.end(), c, c + 4);
                }
            } else {
                const unsigned fraction = v.u8(e.at + 0x1C), stride = v.u8(e.at + 0x1D);
                // Positions: 0 two parts, 1 three. Normals: always three. Coordinates: 0 one part, 1 two.
                const unsigned has = number == 2 ? 2 + parts : number == 3 ? 3 : 1 + parts;
                const unsigned shift = number == 3 ? (kind == src::S8 ? 6u : kind == src::S16 ? 14u : 0u) : fraction;
                for (unsigned i = 0; i < count; ++i)
                    for (unsigned k = 0; k < want; ++k) put32(j.bytes, k < has ? component(v, data + std::size_t(i) * stride + k * bytesOf(kind), kind, shift) : 0.f);
            }
            at += count;
        }
        return j;
    }
    void place(unsigned array, Bytes bytes) {
        out.storage.push_back(std::move(bytes));
        m.arrays[array] = View(out.storage.back());
    }

    std::vector<std::uint16_t> parentOf;
    std::vector<ShapeChoice> choice;                // By shape; empty: the first colour, the first two coordinates
    std::vector<std::array<std::uint32_t, 2>> firsts; // By shape: where its places and its normals start in the joined arrays
    void choose(Shape& s, const ShapeChoice& c) const {
        const bool normal = c.normal && s.has(src::Normal), color = c.color < 2 && s.has(src::Color0 + c.color);
        const auto has = [&](unsigned k) { return c.set[k] < 8 && s.has(src::Texture0 + c.set[k]); };
        const bool set[3]{has(0), has(1), has(1) && has(2)};
        for (Packet& p : s.packets)
            for (Corner& x : p.corners) {
                const auto old = x.index;
                if (color) x.index[src::Color0] = old[src::Color0 + c.color];
                for (unsigned k = 0; k < 3; ++k)
                    if (set[k]) x.index[src::Texture0 + k] = old[src::Texture0 + c.set[k]];
            }
        std::erase_if(s.uses, [](const VertexUse& u) { return u.attribute >= src::Normal && u.attribute <= src::Texture7; });
        if (normal) s.uses.push_back({src::Normal, src::Index16});
        if (color) s.uses.push_back({src::Color0, src::Index16});
        for (unsigned k = 0; k < 3; ++k)
            if (set[k]) s.uses.push_back({src::Texture0 + k, src::Index16});
    }
    void joints() {
        std::vector<Entry> list = part(1);
        std::map<std::size_t, std::uint16_t> number;
        for (std::size_t i = 0; i < list.size(); ++i) number[list[i].at] = std::uint16_t(i);
        std::uint16_t root = 0xFFFF;
        const auto angle = [](float degrees) { return std::int16_t(std::int32_t(std::lround(double(degrees) * 65536 / 360))); };
        for (const Entry& e : list) {
            const std::size_t o = e.at;
            const auto vec = [&](std::size_t p) { return Vec3{v.f32(p), v.f32(p + 4), v.f32(p + 8)}; };
            Joint j;
            j.name = e.name;
            const std::uint32_t flags = v.u32(o + 0x14);
            j.noParentScale = flags >> 5 & 1;
            j.scale = vec(o + 0x20);
            const Vec3 r = vec(o + 0x2C);
            j.rotation = {angle(r.x), angle(r.y), angle(r.z)};
            j.translation = vec(o + 0x38);
            j.low = vec(o + 0x44), j.high = vec(o + 0x50);
            m.joints.push_back(j);
            std::array<float, 12> inverse{};
            for (std::size_t k = 0; k < 12; ++k) inverse[k] = v.f32(o + 0xA0 + k * 4);
            m.inverseBind.push_back(inverse);
            const auto up = v.u32(o + 0x5C);
            if (!up) root = std::uint16_t(&e - list.data());
            parentOf.push_back(up ? number.at(o + std::size_t(std::int32_t(up))) : 0xFFFF);
        }
        if (root == 0xFFFF && !list.empty()) throw FormatError("a skeleton without a root");
    }

    void tree(std::uint16_t joint, const std::vector<std::vector<Node>>& draws) {
        m.nodes.push_back({0x10, joint});
        std::vector<std::uint16_t> children;
        for (std::size_t i = 0; i < parentOf.size(); ++i)
            if (parentOf[i] == joint) children.push_back(std::uint16_t(i));
        if (children.empty() && draws[joint].empty()) return;
        m.nodes.push_back({1, 0});
        for (const Node& n : draws[joint]) m.nodes.push_back(n);
        for (const std::uint16_t c : children) tree(c, draws);
        m.nodes.push_back({2, 0});
    }

    void hierarchy() {
        // Matrix numbers: a joint each, or the mean of several.
        const std::size_t info = base + 0x4C, table = info + v.u32(info + 0x24);
        const std::uint32_t count = v.u32(table);
        std::vector<std::int32_t> node(count);
        for (std::uint32_t i = 0; i < count; ++i) node[i] = std::int32_t(v.u32(table + 4 + i * 4));
        m.drawMatrices.assign(count, {false, 0});
        for (std::uint32_t i = 0; i < count; ++i) m.drawMatrices[i].index = node[i] < 0 ? std::uint16_t(0) : std::uint16_t(node[i]);
        std::vector<std::vector<Node>> draws(m.joints.size());
        struct Draw { std::uint16_t material, shape, node; std::uint8_t priority; };
        std::vector<Draw> all;
        for (const Entry& e : part(0)) {
            std::size_t at = e.at;
            std::vector<Draw> list;
            for (bool more = true; more;) {
                switch (v.u8(at)) {
                case 0: ++at; break;
                case 1: more = false; break;
                case 2: at += 5; break;                 // A joint and its parent's matrix
                case 3: {                               // A mean of matrices
                    const std::uint16_t target = v.u16(at + 1);
                    const unsigned n = v.u8(at + 3);
                    Envelope x;
                    for (unsigned i = 0; i < n; ++i) {
                        const std::uint16_t from = v.u16(at + 4 + i * 6);
                        x.joints.push_back(std::uint16_t(std::max(0, node.at(from))));
                        x.weights.push_back(v.f32(at + 6 + i * 6));
                    }
                    m.drawMatrices.at(target) = {true, std::uint16_t(m.envelopes.size())};
                    m.envelopes.push_back(std::move(x));
                    at += 4 + n * 6;
                    break;
                }
                case 4: list.push_back({v.u16(at + 1), v.u16(at + 3), v.u16(at + 5), v.u8(at + 7)}); at += 8; break;
                case 5: at += 5; break;                 // A joint's matrix for a mean
                case 6: at += 5; break;                 // A copy of a matrix
                default: throw FormatError("unknown command in a model's program");
                }
            }
            if (e.name == "DrawOpa" || e.name == "DrawXlu") all.insert(all.end(), list.begin(), list.end());
        }
        // Everything drawn hangs on the root: the matrices say where it stands.
        const auto root = std::uint16_t(std::find(parentOf.begin(), parentOf.end(), 0xFFFF) - parentOf.begin());
        for (const Draw& d : all) {
            const std::uint16_t owner = d.node < draws.size() ? d.node : root;
            draws[owner].push_back({0x11, d.material});
            draws[owner].push_back({0x12, d.shape});
        }
        if (!m.joints.empty()) tree(root, draws);
        m.nodes.push_back({0, 0});
    }

    void shapes() {
        Joined position = join(2, 3, false), normal = join(3, 3, false), color = join(4, 4, true), texture = join(5, 2, false);
        const Bytes textureBytes = texture.bytes;
        out.storage.reserve(16);
        place(0, std::move(position.bytes));
        place(1, std::move(normal.bytes));
        place(3, std::move(color.bytes));
        place(5, textureBytes);
        place(6, textureBytes);
        m.arrays[7] = m.arrays[6];
        m.formats = {{src::Position, 1, src::F32, 0}, {src::Normal, 0, src::F32, 0}, {src::Color0, 1, src::RGBA8, 0},
                     {src::Texture0, 1, src::F32, 0}, {src::Texture0 + 1, 1, src::F32, 0}, {src::Texture0 + 2, 1, src::F32, 0}};
        for (const Entry& e : part(10)) {
            const std::size_t o = e.at;
            Shape s;
            const auto list = [&](std::size_t tag) { return v.sub(tag + v.u32(tag + 8), v.u32(tag + 4)); };
            Registers r;
            {   // Culling and formats; what does not follow the register commands is not needed
                const View pre = list(o + 0x18);
                try { r.run(pre); } catch (const FormatError&) {}
            }
            const std::uint32_t low = r.cp[0x50], high = r.cp[0x60];
            const auto first = [&](const Joined& j, std::size_t field) -> std::uint32_t {
                const std::int16_t id = v.s16(o + field);
                return id < 0 ? 0 : j.first.at(std::size_t(id));
            };
            for (unsigned a = 0; a < 9; ++a)
                if (low >> a & 1) s.uses.push_back({a, src::Direct});
            const auto use = [&](std::uint32_t attribute, std::uint32_t kind) { if (kind) s.uses.push_back({attribute, kind}); };
            use(src::Position, low >> 9 & 3), use(src::Normal, low >> 11 & 3), use(src::Color0, low >> 13 & 3), use(src::Color1, low >> 15 & 3);
            for (unsigned t = 0; t < 8; ++t) use(src::Texture0 + t, high >> (2 * t) & 3);
            std::array<std::uint32_t, 21> start{};
            start[src::Position] = first(position, 0x48), start[src::Normal] = first(normal, 0x4A), start[src::Color0] = first(color, 0x4C), start[src::Color1] = first(color, 0x4E);
            for (unsigned t = 0; t < 8; ++t) start[src::Texture0 + t] = first(texture, 0x50 + t * 2);

            const std::int32_t single = std::int32_t(v.u32(o + 8));
            s.matrixKind = single >= 0 ? 0 : 3;
            const View code = list(o + 0x24);
            std::array<std::uint16_t, 10> slot;
            slot.fill(0xFFFF);
            Packet packet;
            const auto close = [&] {
                if (packet.primitives.empty()) return;
                if (single >= 0) packet.matrices = {std::uint16_t(single)};
                else packet.matrices.assign(slot.begin(), slot.end());
                s.packets.push_back(std::move(packet));
                packet = {};
            };
            std::size_t at = 0;
            while (at < code.size) {
                const std::uint8_t op = code.u8(at++);
                if (op == 0) continue;
                if (op == 0x20 || op == 0x28 || op == 0x30 || op == 0x38) { // Loads a matrix into a slot
                    const std::uint16_t matrix = code.u16(at), address = code.u16(at + 2);
                    at += 4;
                    if (op == 0x20) { close(); slot.at((address & 0xFFFu) / 12) = matrix; }
                    continue;
                }
                if (op == 0x08) { at += 5; continue; }
                if (!(op & 0x80)) throw FormatError("a shape's list holds something else than primitives");
                const std::uint16_t corners = code.u16(at);
                at += 2;
                packet.primitives.push_back({std::uint8_t(op & 0xF8), std::uint32_t(packet.corners.size()), corners});
                for (std::uint16_t c = 0; c < corners; ++c) {
                    Corner corner{};
                    for (const VertexUse& u : s.uses) {
                        std::uint32_t value;
                        if (u.kind == src::Direct) {
                            if (u.attribute > 8) throw FormatError("a shape holds vertex values in its list");
                            value = code.u8(at++);
                        } else if (u.kind == src::Index8) value = code.u8(at++);
                        else value = code.u16(at), at += 2;
                        corner.index[u.attribute] = value + start[u.attribute];
                    }
                    packet.corners.push_back(corner);
                }
            }
            close();
            if (m.shapes.size() < choice.size()) choose(s, choice[m.shapes.size()]);
            firsts.push_back({start[src::Position], start[src::Normal]});
            m.shapes.push_back(std::move(s));
        }
    }

    std::uint16_t image(const std::string& name, unsigned wrapS, unsigned wrapT, unsigned least, unsigned most) {
        const auto key = std::make_tuple(name, wrapS, wrapT, least, most);
        if (const auto found = images.find(key); found != images.end()) return found->second;
        const auto place = textures.find(name);
        if (place == textures.end()) return 0xFFFF;
        const View t = place->second;
        Image i;
        i.name = name;
        i.width = t.u16(0x1C), i.height = t.u16(0x1E), i.format = std::uint8_t(t.u32(0x20));
        i.levels = std::uint8_t(std::max(1u, t.u32(0x24)));
        i.minLod = t.f32(0x28), i.maxLod = t.f32(0x2C);
        i.wrapS = std::uint8_t(wrapS), i.wrapT = std::uint8_t(wrapT), i.minFilter = std::uint8_t(least), i.magFilter = std::uint8_t(most);
        i.alphaKind = 1;
        if (usesPalette(i.format)) return 0xFFFF;
        std::size_t size = 0;
        for (std::uint8_t l = 0; l < i.levels; ++l) size += levelBytes(i.format, levelSize(i.width, l), levelSize(i.height, l));
        const View p = t.sub(t.u32(0x10), size);
        i.pixels.assign(p.data, p.data + p.size);
        m.images.push_back(std::move(i));
        return images[key] = std::uint16_t(m.images.size() - 1);
    }

    void materials() {
        for (const Entry& e : part(8)) {
            const std::size_t o = e.at;
            Material t;
            t.name = e.name;
            t.source = std::uint16_t(m.materials.size());
            const std::uint32_t flags = v.u32(o + 0x10);
            const unsigned coordinates = v.u8(o + 0x14), stages = v.u8(o + 0x16), indirect = v.u8(o + 0x17);
            t.channelCount = v.u8(o + 0x15);
            t.cull = std::uint8_t(v.u32(o + 0x18));
            t.depthBeforeTexture = v.u8(o + 0x1C) != 0;
            Registers r;
            const std::size_t lists = o + v.u32(o + 0x3C);
            r.run(v.sub(lists, 0x180 - 0));
            const std::size_t tev = o + std::size_t(std::int32_t(v.u32(o + 0x28)));
            r.run(v.sub(tev + 0x20, 0x60 + 0x30 * ((stages + 1) / 2)));

            const std::uint32_t alpha = r.bp[0xF3], z = r.bp[0x40], blend = r.bp[0x41];
            t.alphaTest = {std::uint8_t(alpha >> 16 & 7), std::uint8_t(alpha), std::uint8_t(alpha >> 22 & 3), std::uint8_t(alpha >> 19 & 7), std::uint8_t(alpha >> 8)};
            t.depth = {std::uint8_t(z & 1), std::uint8_t(z >> 1 & 7), std::uint8_t(z >> 4 & 1)};
            t.blend = {std::uint8_t(blend >> 11 & 1 ? 3 : blend & 1 ? 1 : blend >> 1 & 1 ? 2 : 0), std::uint8_t(blend >> 8 & 7), std::uint8_t(blend >> 5 & 7), std::uint8_t(blend >> 12 & 15)};
            t.dither = blend >> 2 & 1;
            const bool always = t.alphaTest.compare0 == 7 && t.alphaTest.compare1 == 7;
            t.mode = flags >> 31 ? 4 : always ? 1 : 2;

            for (unsigned c = 0; c < 2; ++c) {
                const std::size_t x = o + 0x3F0 + c * 0x14;
                const auto color = [&](std::size_t p) { return Color8{v.u8(p), v.u8(p + 1), v.u8(p + 2), v.u8(p + 3)}; };
                t.materialColor[c] = color(x + 4), t.ambientColor[c] = color(x + 8);
                for (unsigned a = 0; a < 2; ++a) {
                    const std::uint32_t k = v.u32(x + 12 + a * 4);
                    t.channel[c * 2 + a] = {std::uint8_t(k >> 1 & 1), std::uint8_t(k & 1), std::uint8_t((k >> 2 & 15) | (k >> 11 & 15) << 4), std::uint8_t(k >> 7 & 3),
                                            std::uint8_t(k >> 9 & 1 ? (k >> 10 & 1 ? 1 : 0) : 2), std::uint8_t(k >> 6 & 1)};
                }
            }

            const std::uint32_t used = v.u32(o + 0x1A8);
            const bool maya = v.u32(o + 0x1AC) == 0;
            for (unsigned c = 0; c < coordinates; ++c) {
                const auto found = r.xf.find(0x1040 + c);
                const std::uint32_t g = found == r.xf.end() ? 5u << 7 : found->second;
                static constexpr std::uint8_t rows[]{src::FromPosition, src::FromNormal, src::FromColor0, src::FromTangent, src::FromBinormal};
                const unsigned row = g >> 7 & 31, kind = g >> 4 & 7;
                const std::uint8_t from = row < 5 ? rows[row] : std::uint8_t(src::FromTexture0 + row - 5);
                Coordinate x{std::uint8_t(kind >= 2 ? src::FromColor : g >> 1 & 1 ? src::Matrix3x4 : src::Matrix2x4), from, src::IdentityMatrix};
                const std::uint32_t f = used >> (c * 4) & 15;
                const std::size_t s = o + 0x1B0 + c * 0x14, k = o + 0x250 + c * 0x34;
                const std::uint8_t mode = v.u8(k + 2);
                if (((f & 1) && (f & 14) != 14) || mode) {
                    TextureMatrix y;
                    y.projection = 1;
                    y.info = std::uint8_t((maya ? 0x80 : 0) | (mode == 1 ? 7 : mode == 2 ? 9 : mode >= 3 ? 7 : 0));
                    y.center = {0.5f, 0.5f, 0.5f};
                    y.scaleS = v.f32(s), y.scaleT = v.f32(s + 4);
                    y.rotation = std::int16_t(std::lround(double(v.f32(s + 8)) * 65536 / 360));
                    y.translationS = v.f32(s + 12), y.translationT = v.f32(s + 16);
                    for (std::size_t a = 0; a < 3; ++a)
                        for (std::size_t b = 0; b < 4; ++b) y.effect[a][b] = v.f32(k + 4 + (a * 4 + b) * 4);
                    y.effect[3][3] = 1;
                    t.matrices[c] = y;
                    x.matrix = std::uint8_t(src::TextureMatrixFirst + c * 3);
                }
                t.coordinates.push_back(x);
            }

            t.images.fill(0xFFFF);
            const std::uint32_t maps = v.u32(o + 0x2C);
            for (std::uint32_t i = 0; i < maps; ++i) {
                const std::size_t p = o + v.u32(o + 0x30) + i * 0x34;
                const std::uint32_t map = v.u32(p + 0x10);
                if (map < 8) t.images[map] = image(v.text(p + std::size_t(std::int32_t(v.u32(p)))), v.u32(p + 0x18), v.u32(p + 0x1C), v.u32(p + 0x20), v.u32(p + 0x24));
            }

            const auto eleven = [](std::uint32_t x) { return std::int16_t(std::int32_t(x << 21) >> 21); };
            for (unsigned k = 0; k < 4; ++k) {
                const auto& q = r.konst[k];
                t.konst[k] = {std::uint8_t(q[0]), std::uint8_t(q[1] >> 12), std::uint8_t(q[1]), std::uint8_t(q[0] >> 12)};
                const auto& c = r.color[(k + 1) % 4]; // The file's register 0 is the last stage's result
                t.registers[k] = {eleven(c[0]), eleven(c[1] >> 12), eleven(c[1]), eleven(c[0] >> 12)};
                const std::uint32_t rg = r.bp[0xF6 + k * 2], ba = r.bp[0xF7 + k * 2];
                t.swapTable[k] = {std::uint8_t(rg & 3), std::uint8_t(rg >> 2 & 3), std::uint8_t(ba & 3), std::uint8_t(ba >> 2 & 3)};
            }
            for (unsigned k = 0; k < stages; ++k) {
                const std::uint32_t order = r.bp[0x28 + k / 2] >> (k & 1 ? 12 : 0), select = r.bp[0xF6 + k / 2] >> (k & 1 ? 14 : 4);
                const std::uint32_t c = r.bp[0xC0 + k * 2], a = r.bp[0xC1 + k * 2];
                Order w;
                if (order >> 6 & 1) w.map = std::uint8_t(order & 7), w.coordinate = std::uint8_t(order >> 3 & 7);
                const unsigned channel = order >> 7 & 7;
                w.channel = channel == 0 ? 4 : channel == 1 ? 5 : channel == 7 ? 0xFF : std::uint8_t(channel + 2);
                t.orders.push_back(w);
                Stage s;
                const auto calc = [](std::uint32_t x, std::uint8_t& op, std::uint8_t& bias, std::uint8_t& scale, std::uint8_t& clamp, std::uint8_t& to) {
                    op = x >> 18 & 1, bias = x >> 16 & 3, scale = x >> 20 & 3, clamp = x >> 19 & 1, to = x >> 22 & 3;
                    if (bias == 3) op = std::uint8_t(8 + op + scale * 2), bias = 0, scale = 0;
                };
                s.color = {std::uint8_t(c >> 12 & 15), std::uint8_t(c >> 8 & 15), std::uint8_t(c >> 4 & 15), std::uint8_t(c & 15)};
                calc(c, s.colorOp, s.colorBias, s.colorScale, s.colorClamp, s.colorOut);
                s.alpha = {std::uint8_t(a >> 13 & 7), std::uint8_t(a >> 10 & 7), std::uint8_t(a >> 7 & 7), std::uint8_t(a >> 4 & 7)};
                calc(a, s.alphaOp, s.alphaBias, s.alphaScale, s.alphaClamp, s.alphaOut);
                t.stages.push_back(s);
                t.swaps.push_back({std::uint8_t(a & 3), std::uint8_t(a >> 2 & 3)});
                t.konstColor.push_back(std::uint8_t(select & 31));
                t.konstAlpha.push_back(std::uint8_t(select >> 5 & 31));
            }
            t.indirect.enabled = false; // Bent coordinates: five water materials, drawn without the bend for now
            (void)indirect;
            m.materials.push_back(std::move(t));
        }
    }
};

} // namespace
} // namespace ww::convert
