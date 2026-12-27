// swanim: turns joint animations (CHR0) of Skyward Sword into the port's own files, for one model.
// swanim <model archive> <its brres path regex> <model name> <animation archive> <brres path regex> <animation name regex> <folder>
#include "brres_file.hpp"
#include "render/anim_format.h"

#include <bit>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <regex>

using namespace ww::convert;

namespace {

Bytes readFile(const char* path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw FormatError(std::string("cannot read ") + path);
    return lzDecode(View(*std::make_unique<Bytes>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>())));
}
std::vector<PackedFile> brresFiles(View archive, const std::regex& where) {
    std::vector<PackedFile> files;
    const std::function<void(View, const std::string&)> walk = [&](View v, const std::string& prefix) {
        for (PackedFile& p : openU8(v)) {
            p.path = prefix + p.path;
            if (p.data.size > 0x20 && p.data.u32(0) == 0x55AA382D) walk(p.data, p.path + ":");
            else if (p.data.starts("bres") && std::regex_search(p.path, where)) files.push_back(p);
        }
    };
    walk(archive, "");
    return files;
}

class Writer {
public:
    Bytes bytes;
    template <class T> std::uint32_t put(const T& v) {
        const std::size_t at = bytes.size();
        bytes.resize(at + sizeof(T));
        std::memcpy(bytes.data() + at, &v, sizeof(T));
        return std::uint32_t(at);
    }
    void align(std::size_t n) { while (bytes.size() % n) bytes.push_back(0); }
};

using native::Track;

// One number over time. `at` is where the file has it; the pointer counts from the node.
std::uint32_t track(View v, std::size_t node, std::size_t at, Track kind, unsigned frames, Writer& out) {
    if (kind == Track::Constant) return v.u32(at);
    const std::size_t from = node + std::size_t(std::int32_t(v.u32(at)));
    out.align(4);
    const auto start = std::uint32_t(out.bytes.size());
    if (kind == Track::Keys32 || kind == Track::Keys48 || kind == Track::Keys96) {
        const std::uint16_t count = v.u16(from);
        out.put(native::KeyHead{count, 0, v.f32(from + 4)});
        std::size_t keys = from + 8;
        if (kind != Track::Keys96) out.put(native::KeyScale{v.f32(keys), v.f32(keys + 4)}), keys += 8;
        for (std::size_t i = 0; i < count; ++i)
            if (kind == Track::Keys32) out.put(v.u32(keys + i * 4));
            else if (kind == Track::Keys48) out.put(native::Key48{v.s16(keys + i * 6), v.u16(keys + i * 6 + 2), v.s16(keys + i * 6 + 4)});
            else out.put(native::Key96{v.f32(keys + i * 12), v.f32(keys + i * 12 + 4), v.f32(keys + i * 12 + 8)});
    } else {
        std::size_t values = from;
        if (kind != Track::Steps32) out.put(native::KeyScale{v.f32(from), v.f32(from + 4)}), values += 8;
        for (std::size_t i = 0; i <= frames; ++i) // The game reads one more than there are frames
            if (kind == Track::Steps8) out.put(v.u8(values + i));
            else if (kind == Track::Steps16) out.put(v.u16(values + i * 2));
            else out.put(v.f32(values + i * 4));
    }
    return start;
}

Bytes convert(View v, std::size_t chr, const std::vector<Joint>& joints, unsigned& found, unsigned& scaled) {
    if (v.u32(chr) != 0x43485230 || v.u32(chr + 8) != 5) throw FormatError("no CHR0 of version 5");
    const unsigned frames = v.u16(chr + 0x20), nodes = v.u16(chr + 0x22);
    Writer w;
    w.put(native::Anim{native::kAnimMagic, native::kAnimVersion, std::uint16_t(joints.size()), std::uint16_t(frames), std::uint16_t(v.u32(chr + 0x24)), std::uint32_t(sizeof(native::Anim)), 0});
    std::vector<native::JointTracks> all(joints.size());
    for (auto& j : all) j = {};
    for (std::size_t i = 0; i < joints.size(); ++i) w.put(all[i]);
    const std::size_t dictionary = chr + v.u32(chr + 0x10);
    for (unsigned n = 1; n <= v.u32(dictionary + 4); ++n) {
        const std::size_t node = dictionary + v.u32(dictionary + 8 + n * 16 + 12);
        const std::string name = v.text(node + std::size_t(std::int32_t(v.u32(node))));
        std::size_t j = 0;
        while (j < joints.size() && joints[j].name != name) ++j;
        if (j == joints.size()) continue;
        ++found;
        const std::uint32_t flags = v.u32(node + 4);
        std::size_t at = node + 8;
        static constexpr Track keys[]{Track::Constant, Track::Keys32, Track::Keys48, Track::Keys96};
        static constexpr Track steps[]{Track::Steps8, Track::Steps16, Track::Steps32};
        native::JointTracks& t = all[j];
        for (unsigned part = 0; part < 3; ++part) { // Size, turn, place
            if (!(flags >> (22 + part) & 1)) {
                // Nothing for it: the model's own, or none at all.
                const bool own = flags >> (7 + part) & 1;
                for (unsigned c = 0; c < 3; ++c) t.kind[part * 3 + c] = own ? Track::Rest : Track::Constant, t.value[part * 3 + c] = !own && part == 0 ? std::bit_cast<std::uint32_t>(1.f) : 0;
                continue;
            }
            Track kind;
            if (part == 1) {
                const unsigned k = flags >> 27 & 7;
                kind = k < 4 ? keys[k] : k < 7 ? steps[k - 4] : throw FormatError("unknown kind of turn");
            } else kind = keys[flags >> (part ? 30 : 25) & 3];
            const bool uniform = part == 0 && (flags >> 4 & 1);
            for (unsigned c = 0; c < 3; ++c) {
                const unsigned to = part * 3 + c;
                if (uniform && c) { t.kind[to] = t.kind[0], t.value[to] = t.value[0]; continue; }
                t.kind[to] = flags >> (13 + part * 3 + c) & 1 ? Track::Constant : kind;
                t.value[to] = track(v, node, at, t.kind[to], frames, w);
                at += 4;
            }
        }
        for (unsigned c = 0; c < 3; ++c) scaled += t.kind[c] != Track::Rest && !(t.kind[c] == Track::Constant && t.value[c] == std::bit_cast<std::uint32_t>(1.f));
    }
    (void)nodes;
    w.align(4);
    std::memcpy(w.bytes.data() + sizeof(native::Anim), all.data(), all.size() * sizeof all[0]);
    const auto size = std::uint32_t(w.bytes.size());
    std::memcpy(w.bytes.data() + offsetof(native::Anim, size), &size, 4);
    return std::move(w.bytes);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 8) { std::fprintf(stderr, "usage: swanim <model archive> <brres regex> <model name> <animation archive> <brres regex> <animation regex> <folder>\n"); return 2; }
    try {
        const Bytes models = readFile(argv[1]);
        std::vector<Joint> joints;
        for (const PackedFile& p : brresFiles(models, std::regex(argv[2]))) joints = joints.empty() ? readBrresJoints(p.data, argv[3]) : joints;
        if (joints.empty()) throw FormatError(std::string("no model ") + argv[3]);
        const Bytes archive = readFile(argv[4]);
        const std::regex which(argv[6]);
        std::filesystem::create_directories(argv[7]);
        std::size_t total = 0, original = 0;
        unsigned count = 0;
        const auto one = [&](View brres, const std::string& name, std::size_t at) {
            unsigned found = 0, scaled = 0;
            const Bytes b = convert(brres, at, joints, found, scaled);
            if (!found) return;
            std::ofstream out(std::filesystem::path(argv[7]) / (name + ".wanm"), std::ios::binary);
            out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
            total += b.size(), original += brres.u32(at + 4), ++count;
            std::printf("%-20s %4u frames  %2u joints  %6zu bytes%s\n", name.c_str(), brres.u16(at + 0x20), found, b.size(), scaled ? "  (changes sizes)" : "");
        };
        for (const PackedFile& p : brresFiles(archive, std::regex(argv[5]))) {
            for (const NamedPlace& e : brresGroup(p.data, "AnmChr"))
                if (std::regex_search(e.name, which)) one(p.data, e.name, e.at);
            for (const NamedPlace& e : brresGroup(p.data, "External")) { // Each one compressed: a BRRES of its own
                if (!e.name.ends_with(".rchaC") || !std::regex_search(e.name.substr(0, e.name.size() - 6), which)) continue;
                const Bytes inner = lzDecode(p.data.sub(e.at, p.data.size - e.at));
                for (const NamedPlace& k : brresGroup(View(inner), "AnmChr")) one(View(inner), k.name, k.at);
            }
        }
        std::printf("%u animations, %zu bytes (%zu on the disc, unpacked)\n", count, total, original);
        return count ? 0 : 1;
    } catch (const std::exception& e) { std::fprintf(stderr, "swanim: %s\n", e.what()); return 1; }
}
