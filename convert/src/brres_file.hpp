#pragma once
// Models of Skyward Sword (BRRES files with MDL0 and TEX0 parts, nw4r::g3d) as the same plain values as model_file.hpp.
#include "model_file.hpp"
#include <map>
#include <string>
#include <vector>

namespace ww::convert {

Bytes lzDecode(View v);                             // LZ77 of kinds 0x10 and 0x11; other bytes come back unchanged
struct PackedFile { std::string path; View data; };
std::vector<PackedFile> openU8(View v);             // The views point into v

struct BrresModel {
    std::string name;
    Model model;                                    // Its array views point into `storage`
    std::vector<Bytes> storage;
};
using TexturePlaces = std::map<std::string, View>;  // TEX0 by name, of every BRRES the scene has loaded
void addTextures(View brres, TexturePlaces& places);
std::vector<BrresModel> readBrresModels(View brres, const TexturePlaces& textures);

struct NamedPlace { std::string name; std::size_t at; };
std::vector<NamedPlace> brresGroup(View brres, const char* prefix); // What a kind of part holds: names and places
std::vector<Joint> readBrresJoints(View brres, const std::string& model); // Empty when it has no such model

} // namespace ww::convert
