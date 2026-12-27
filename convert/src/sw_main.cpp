// swconvert: turns Skyward Sword's archives (already copied from the owner's disc) into the port's own model files.
#include "brres_file.hpp"
#include "native_model.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <regex>
#include <cstdlib>
namespace ww::convert { std::string describeProgram(const Material& m); }
using namespace ww::convert;
int main(int argc, char** argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: swconvert <archive.arc[.LZ]> <brres path regex> <model name regex> <folder>\n"); return 2; }
    try {
        std::ifstream f(argv[1], std::ios::binary);
        const Bytes raw((std::istreambuf_iterator<char>(f)), {}), arc = lzDecode(raw);
        const std::regex where(argv[2]), which(argv[3]);
        std::filesystem::create_directories(argv[4]);
        std::vector<PackedFile> files;
        const auto walk = [&](auto&& self, View v, const std::string& prefix) -> void {
            for (PackedFile& p : openU8(v)) {
                p.path = prefix + p.path;
                if (p.data.size > 0x20 && p.data.u32(0) == 0x55AA382D) self(self, p.data, p.path + ":");
                else if (p.data.starts("bres")) files.push_back(p);
            }
        };
        walk(walk, View(arc), "");
        TexturePlaces textures;
        for (const PackedFile& p : files)
            if (std::regex_search(p.path, where)) addTextures(p.data, textures);
        // More archives that only lend textures: <archive> <brres path regex>, any number of pairs.
        std::vector<std::unique_ptr<Bytes>> lenders;
        for (int i = 5; i + 1 < argc; i += 2) {
            std::ifstream g(argv[i], std::ios::binary);
            const Bytes packed((std::istreambuf_iterator<char>(g)), {});
            lenders.push_back(std::make_unique<Bytes>(lzDecode(packed)));
            const std::size_t from = files.size();
            walk(walk, View(*lenders.back()), "");
            const std::regex lend(argv[i + 1]);
            for (std::size_t k = from; k < files.size(); ++k)
                if (std::regex_search(files[k].path, lend)) addTextures(files[k].data, textures);
            files.erase(files.begin() + std::ptrdiff_t(from), files.end());
        }
        // The game paints these small light maps in every picture (EGG::LightTexture). Here: a still one, bright above.
        // The town's materials double the result, so its map stays near one half.
        Bytes multiply(0x40 + 32 * 32), add(0x40 + 32 * 32), town(0x40 + 32 * 32);
        for (Bytes* b : {&multiply, &add, &town}) {
            (*b)[0x13] = 0x40, (*b)[0x1D] = 32, (*b)[0x1F] = 32, (*b)[0x23] = 1, (*b)[0x27] = 1;
            for (unsigned y = 0; y < 32; ++y)
                for (unsigned x = 0; x < 32; ++x) // Tiles of 8 x 4
                    (*b)[0x40 + ((y / 4) * 4 + x / 8) * 32 + (y % 4) * 8 + x % 8] = b == &add ? 0 : std::uint8_t(b == &town ? 158 - y * 2 : 255 - y * 3);
        }
        for (const char* n : {"LmBGMulti", "LmBGMulti00", "LmBGMulti01", "LmBGMulti02"}) textures[n] = View(town);
        for (const char* n : {"LmChaSkin", "LmChaMulti"}) textures[n] = View(multiply);
        for (const char* n : {"LmBGAdd", "LmChaAdd"}) textures[n] = View(add);
        ConvertReport report;
        int failures = 0;
        for (const PackedFile& p : files) {
            if (!std::regex_search(p.path, where)) continue;
            for (BrresModel& m : readBrresModels(p.data, textures)) {
                for (Material& t : m.model.materials) // PENDING: the look compiler finds no plan for its last step (a tint of the cliffs' edges)
                    if ((t.name == "A_cmn_Ciff" || t.name == "A_sand") && t.stages.size() == 3) t.stages.pop_back(), t.orders.pop_back(), t.swaps.pop_back(), t.konstColor.pop_back(), t.konstAlpha.pop_back();
                if (!std::regex_search(m.name, which)) continue;
                for (Material& t : m.model.materials) // The game's palette paints the sky; here: a clear day
                    if (t.name == "MA05_A_of_sky01") t.konst[3] = {178, 221, 250, 255}, t.registers[2] = {52, 122, 214, 255};
                    else if (t.name.starts_with("MA05_C_of")) t.konst[3] = {196, 214, 236, 255}, t.registers[1] = {250, 252, 255, 200};
                if (std::getenv("SW_LOOKS"))
                    for (const Material& t : m.model.materials) {
                        std::printf("%s / %s: mode %u lit %u/%u matsrc %u ambsrc %u mask %02x mat %u,%u,%u,%u amb %u,%u,%u,%u blend %u %u %u\n", m.name.c_str(), t.name.c_str(), t.mode, t.channel[0].lit, t.channel[1].lit, t.channel[0].materialSource, t.channel[0].ambientSource, t.channel[0].lightMask,
                                    t.materialColor[0].r, t.materialColor[0].g, t.materialColor[0].b, t.materialColor[0].a, t.ambientColor[0].r, t.ambientColor[0].g, t.ambientColor[0].b, t.ambientColor[0].a, t.blend.mode, t.blend.source, t.blend.destination);
                        for (unsigned k = 0; k < 4; ++k) std::printf("   reg%u %d,%d,%d,%d konst %u,%u,%u,%u\n", k, t.registers[k].r, t.registers[k].g, t.registers[k].b, t.registers[k].a, t.konst[k].r, t.konst[k].g, t.konst[k].b, t.konst[k].a);
                        std::printf("%s\n", describeProgram(t).c_str());
                    }
                try {
                    const Bytes b = nativeModel(m.model, {}, p.path + "/" + m.name, report);
                    std::ofstream out(std::filesystem::path(argv[4]) / (m.name + ".wmdl"), std::ios::binary);
                    out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
                    std::printf("%-24s %8.1f KB  shapes %zu  materials %zu  images %zu  joints %zu  matrices %zu\n", m.name.c_str(), double(b.size()) / 1024, m.model.shapes.size(), m.model.materials.size(), m.model.images.size(), m.model.joints.size(), m.model.drawMatrices.size());
                } catch (const std::exception& e) { ++failures; std::printf("FAIL %s: %s\n", m.name.c_str(), e.what()); }
            }
        }
        report.print();
        return failures != 0;
    } catch (const std::exception& e) { std::fprintf(stderr, "swconvert: %s\n", e.what()); return 1; }
}
