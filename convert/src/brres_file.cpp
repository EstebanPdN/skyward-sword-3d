#include "brres_reader.hpp"

namespace ww::convert {

Bytes lzDecode(View v) {
    const std::uint8_t kind = v.size ? v.u8(0) : 0;
    if (kind != 0x10 && kind != 0x11) return Bytes(v.data, v.data + v.size);
    std::size_t size = std::size_t(v.u8(1)) | std::size_t(v.u8(2)) << 8 | std::size_t(v.u8(3)) << 16, at = 4;
    if (!size) size = std::size_t(v.u8(4)) | std::size_t(v.u8(5)) << 8 | std::size_t(v.u8(6)) << 16 | std::size_t(v.u8(7)) << 24, at = 8;
    if (size > (256u << 20)) throw FormatError("a compressed file that is too large");
    Bytes out;
    out.reserve(size);
    while (out.size() < size) {
        const std::uint8_t flags = v.u8(at++);
        for (int bit = 7; bit >= 0 && out.size() < size; --bit) {
            if (!(flags >> bit & 1)) { out.push_back(v.u8(at++)); continue; }
            const unsigned a = v.u8(at), b = v.u8(at + 1);
            std::size_t length, back;
            if (kind == 0x10) length = (a >> 4) + 3, back = ((a & 15) << 8 | b) + 1, at += 2;
            else if (a >> 4 == 0) length = ((a & 15) << 4 | b >> 4) + 0x11, back = ((b & 15) << 8 | v.u8(at + 2)) + 1u, at += 3;
            else if (a >> 4 == 1) length = ((a & 15) << 12 | b << 4 | v.u8(at + 2) >> 4) + 0x111u, back = ((v.u8(at + 2) & 15u) << 8 | v.u8(at + 3)) + 1u, at += 4;
            else length = (a >> 4) + 1, back = ((a & 15) << 8 | b) + 1, at += 2;
            if (back > out.size()) throw FormatError("a compressed file that points before its start");
            for (std::size_t i = 0; i < length && out.size() < size; ++i) out.push_back(out[out.size() - back]);
        }
    }
    return out;
}

std::vector<PackedFile> openU8(View v) {
    if (v.size < 0x20 || v.u32(0) != 0x55AA382D) throw FormatError("no U8 archive");
    const std::size_t root = v.u32(4), count = v.u32(root + 8), names = root + count * 12;
    std::vector<PackedFile> files;
    std::vector<std::pair<std::size_t, std::string>> open{{count, ""}};
    for (std::size_t i = 1; i < count; ++i) {
        while (i >= open.back().first && open.size() > 1) open.pop_back();
        const std::uint32_t head = v.u32(root + i * 12), a = v.u32(root + i * 12 + 4), b = v.u32(root + i * 12 + 8);
        const std::string path = open.back().second + v.text(names + (head & 0xFFFFFF));
        if (head >> 24) open.push_back({b, path + "/"});
        else files.push_back({path, v.sub(a, b)});
    }
    return files;
}

void addTextures(View brres, TexturePlaces& places) {
    for (const Entry& e : group(brres, "Textures")) places[e.name] = brres.sub(e.at, brres.u32(e.at + 4));
}

std::vector<BrresModel> readBrresModels(View brres, const TexturePlaces& textures) {
    std::vector<BrresModel> all;
    for (const Entry& e : group(brres, "3DModels")) {
        if (brres.u32(e.at + 8) != 11) throw FormatError("model version " + std::to_string(brres.u32(e.at + 8)));
        BrresModel x;
        x.name = e.name;
        Reader r{brres, e.at, textures, x, x.model, {}, {}, {}};
        x.model.flags = brres.u32(e.at + 0x4C + 8) == 2 ? 2 : 0;
        r.joints();
        r.hierarchy();
        r.shapes();
        r.materials();
        all.push_back(std::move(x)); // The arrays' bytes stay where they are: only their owner moves
    }
    return all;
}

std::vector<NamedPlace> brresGroup(View brres, const char* prefix) {
    std::vector<NamedPlace> out;
    for (const Entry& e : group(brres, prefix)) out.push_back({e.name, e.at});
    return out;
}

std::vector<Joint> readBrresJoints(View brres, const std::string& model) {
    for (const Entry& e : group(brres, "3DModels")) {
        if (e.name != model) continue;
        BrresModel x;
        const TexturePlaces none;
        Reader r{brres, e.at, none, x, x.model, {}, {}, {}};
        r.joints();
        return x.model.joints;
    }
    return {};
}

} // namespace ww::convert
