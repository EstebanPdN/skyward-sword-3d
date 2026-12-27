#pragma once
// Models and material tables of the disc as the port's own files (render/native_format.h).
#include "model_file.hpp"
#include "render/native_format.h"
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

namespace ww::convert {

struct ModelOptions {
    bool keepArrays{};      // The game bends this model on the processor: it needs the positions of the source
    bool keepOrder{};       // Triangles stay in the source's order
    bool ownMatrices{};     // Skyward Sword: a pose is the game's own array of matrices, a shape names them by its numbers
};

// What the conversion of all models found out. Safe to use from several threads.
class ConvertReport {
public:
    void count(const std::string& what, std::size_t n = 1);
    void note(const std::string& what, const std::string& where); // Counts, and keeps the first example
    void print() const;
private:
    mutable std::mutex lock_;
    std::map<std::string, std::size_t> counts_;
    std::map<std::string, std::pair<std::size_t, std::string>> notes_;
};

struct MeshOut {
    std::vector<native::Shape> shapes;      // Without the places of vertices, indices and sources
    std::vector<native::Group> groups;
    std::vector<std::uint16_t> matrixTable;
    std::vector<native::Cluster> clusters;
    std::vector<Bytes> vertices;
    std::vector<std::vector<std::uint16_t>> indices;
    std::vector<std::vector<native::SourceIndex>> sources;
};
MeshOut nativeMeshes(const Model& m, const ModelOptions& options, const std::string& path, ConvertReport& report);
native::PixelState nativePixels(const Material& t, const std::string& where, ConvertReport& report);
Bytes nativeModel(const Model& m, const ModelOptions& options, const std::string& path, ConvertReport& report);
Bytes nativeTable(const Model& m, const std::string& path, ConvertReport& report); // Of a model that has materials and images only

} // namespace ww::convert
