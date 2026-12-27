#include "model.hpp"

#include <3ds.h>
#include <cstdio>
#include <cstring>

namespace viewer {
namespace {

using namespace native;

constexpr Matrix kUnit{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
constexpr float kTurn = 3.14159265f / 32768;

std::uint16_t big(const std::uint8_t* p) { return std::uint16_t(p[0] << 8 | p[1]); } // The hierarchy is as on the disc

Matrix jointMatrix(const float* scale, const float* turn, const float* place) { // turn in radians
    const float sx = std::sin(turn[0]), cx = std::cos(turn[0]);
    const float sy = std::sin(turn[1]), cy = std::cos(turn[1]);
    const float sz = std::sin(turn[2]), cz = std::cos(turn[2]);
    Matrix m{{{cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz, place[0]},
              {cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz, place[1]},
              {-sy, sx * cy, cx * cy, place[2]}}};
    for (auto& row : m.m)
        for (int i = 0; i < 3; ++i) row[i] *= scale[i];
    return m;
}

// The four ways the game's models build a texture matrix from size, turn, centre and place.
Matrix textureMatrix(const TextureMatrix& t, bool newer) {
    const float s = std::sin(t.rotation * kTurn), c = std::cos(t.rotation * kTurn);
    Matrix m = kUnit;
    const int place = newer ? 2 : 3;
    if (t.info & 0x80) {             // As Maya does it
        const float x = t.translateS - 0.5f, y = t.translateT - 0.5f;
        m.m[0][0] = t.scaleS * c, m.m[0][1] = t.scaleT * s;
        m.m[1][0] = -t.scaleS * s, m.m[1][1] = t.scaleT * c;
        m.m[0][place] = x * c - s * (y + t.scaleT) + 0.5f;
        m.m[1][place] = -x * s - c * (y + t.scaleT) + 0.5f;
    } else {
        const float a = t.scaleS * c, b = t.scaleS * s, d = t.scaleT * s, e = t.scaleT * c;
        m.m[0][0] = a, m.m[0][1] = -b, m.m[1][0] = d, m.m[1][1] = e;
        m.m[0][place] = -a * t.center[0] + b * t.center[1] + t.center[0] + t.translateS;
        m.m[1][place] = -d * t.center[0] - e * t.center[1] + t.center[1] + t.translateT;
    }
    return m;
}

} // namespace

Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 4; ++j) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        r.m[i][3] += a.m[i][3];
    }
    return r;
}
void transform(const Matrix& m, const float* p, float* r) {
    for (int i = 0; i < 3; ++i) r[i] = m.m[i][0] * p[0] + m.m[i][1] * p[1] + m.m[i][2] * p[2] + m.m[i][3];
}
Matrix placed(float x, float y, float z, float degrees, float size) {
    const float s = std::sin(degrees * 0.01745329252f) * size, c = std::cos(degrees * 0.01745329252f) * size;
    return {{{c, 0, s, x}, {0, size, 0, y}, {-s, 0, c, z}}};
}
Matrix lookAt(const float* eye, const float* target) {
    float z[3]{eye[0] - target[0], eye[1] - target[1], eye[2] - target[2]};
    const float l = 1 / std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    for (float& v : z) v *= l;
    const float side = 1 / std::sqrt(z[0] * z[0] + z[2] * z[2] + 1e-12f);
    const float x[3]{z[2] * side, 0, -z[0] * side};
    const float y[3]{z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    Matrix m;
    const float* rows[3]{x, y, z};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) m.m[i][j] = rows[i][j];
        m.m[i][3] = -(rows[i][0] * eye[0] + rows[i][1] * eye[1] + rows[i][2] * eye[2]);
    }
    return m;
}
// As the game's library makes it: depth from -w at the near plane to 0 at the far one.
void perspective(float degrees, float aspect, float n, float f, float (&p)[4][4]) {
    std::memset(p, 0, sizeof p);
    const float c = 1 / std::tan(degrees * 0.00872664626f);
    p[0][0] = c / aspect, p[1][1] = c;
    p[2][2] = -n / (f - n), p[2][3] = -f * n / (f - n);
    p[3][2] = -1;
}

void poseOf(const LoadedModel& model, const LoadedAnim* anim, float frame, const Held* held, unsigned heldCount, std::vector<Matrix>& pose) {
    const Model& h = *model.file;
    if (anim && anim->head().jointCount != h.jointCount) anim = nullptr;
    pose.assign(std::size_t(h.jointCount) + h.envelopeCount, kUnit);
    struct Above { Matrix matrix; float scale[3]; };
    static std::vector<Above> parents; // Kept for its memory
    parents.assign(1, {kUnit, {1, 1, 1}});
    Above last = parents[0];
    for (const auto* p = model.at<std::uint8_t>(h.hierarchy);; p += 4) {
        const unsigned kind = big(p), number = big(p + 2);
        if (!kind) break;
        if (kind == 1) parents.push_back(last);
        else if (kind == 2) { if (parents.size() > 1) parents.pop_back(); }
        else if (kind == 0x10) {
            const Joint& j = model.at<Joint>(h.joints)[number];
            const Above& up = parents.back();
            float v[9]{j.scale[0], j.scale[1], j.scale[2], 0, 0, 0, j.translation[0], j.translation[1], j.translation[2]};
            constexpr float kDegrees = 180.f / 32768;
            for (int i = 0; i < 3; ++i) v[3 + i] = float(j.rotation[i]) * kDegrees;
            if (anim) sample(*anim, number, frame, v);
            for (int i = 0; i < 3; ++i) v[3 + i] *= 0.01745329252f;
            Matrix local = jointMatrix(v, v + 3, v + 6);
            if (j.noParentScale) // As Maya does it: the parent's size moves the joint, but does not stretch it
                for (int r = 0; r < 3; ++r)
                    if (up.scale[r] != 1 && up.scale[r] != 0)
                        for (int c = 0; c < 3; ++c) local.m[r][c] /= up.scale[r];
            last.matrix = multiply(up.matrix, local);
            for (int i = 0; i < 3; ++i) last.scale[i] = v[i];
            for (unsigned i = 0; i < heldCount; ++i)
                if (held[i].joint == number) last.matrix = held[i].place;
            pose[number] = last.matrix;
        }
    }
    const auto* counts = model.at<std::uint8_t>(h.envelopeSizes);
    const auto* numbers = model.at<std::uint16_t>(h.envelopeJoints);
    const auto* weights = model.at<float>(h.envelopeWeights);
    const auto* bind = model.at<Matrix>(h.inverseBind);
    for (unsigned e = 0; e < h.envelopeCount; ++e) {
        Matrix sum{};
        for (unsigned i = 0; i < counts[e]; ++i, ++numbers, ++weights) {
            const Matrix one = multiply(pose[*numbers], bind[*numbers]);
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c) sum.m[r][c] += one.m[r][c] * *weights;
        }
        pose[h.jointCount + e] = sum;
    }
}

std::unique_ptr<LoadedModel> load(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::rewind(f);
    void* memory = linearMemAlign(std::size_t(size), kGpuAlign);
    const bool read = memory && std::fread(memory, 1, std::size_t(size), f) == std::size_t(size);
    std::fclose(f);
    auto m = std::make_unique<LoadedModel>();
    m->file = static_cast<Model*>(memory);
    if (!read || m->file->magic != kModelMagic || m->file->version != kVersion) {
        linearFree(memory);
        return nullptr;
    }
    svcFlushProcessDataCache(CUR_PROCESS_HANDLE, u32(memory), u32(size));

    const Model& h = *m->file;
    unsigned material = 0;
    for (const auto* p = m->at<std::uint8_t>(h.hierarchy);; p += 4) {
        const unsigned kind = big(p), number = big(p + 2);
        if (!kind) break;
        if (kind == 0x11) material = number;
        else if (kind == 0x12) m->parts.push_back({std::uint16_t(material), std::uint16_t(number)});
    }
    poseOf(*m, nullptr, 0, nullptr, 0, m->pose);

    static constexpr Matrix half{{{0.5f, 0, 0.5f, 0}, {0, -0.5f, 0.5f, 0}, {0, 0, 1, 0}}};
    static constexpr Matrix halfOld{{{0.5f, 0, 0, 0.5f}, {0, -0.5f, 0, 0.5f}, {0, 0, 1, 0}}};
    for (unsigned k = 0; k < h.materialCount; ++k) {
        const Material& a = m->materials()[k];
        LoadedModel::Textures t{};
        for (unsigned u = 0; u < 3; ++u) {
            const unsigned n = m->at<Look>(a.look)->coordinate[u].matrix;
            if (n >= 8 || !a.matrix[n]) continue;
            const auto& from = *m->at<TextureMatrix>(a.matrix[n]);
            const unsigned mode = from.info & 0x7F;
            const bool newer = mode >= 7 && mode != 10;
            Matrix r = textureMatrix(from, newer);
            if (newer) r = multiply(r, half);
            else if (mode == 6 || mode == 10) r = multiply(r, halfOld);
            t.matrix[u] = r;
            t.used[u] = true;
            if (mode == 2 || mode == 5 || mode == 8 || mode >= 10) t.world |= std::uint8_t(1u << u);
        }
        m->textures.push_back(t);
    }
    return m;
}

void surfaceOf(const LoadedModel& model, unsigned number, render::Surface& s) {
    const Material& m = model.materials()[number];
    const Look& look = *model.at<Look>(m.look);
    s = {};
    s.look = &look;
    for (unsigned u = 0; u < 3; ++u) {
        if (look.unit[u] < 8 && m.image[look.unit[u]] != 0xFFFF) s.image[u] = model.images() + m.image[look.unit[u]];
        if (model.textures[number].used[u]) s.texture[u] = &model.textures[number].matrix[u];
    }
    s.worldTextures = model.textures[number].world;
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 4; ++c) s.colors.color[r][c] = m.color[r][c];
    std::memcpy(s.colors.konst, m.konst, sizeof m.konst);
    std::memcpy(s.colors.fog, m.fog.color, 4);
    std::memcpy(s.colors.material, m.materialColor, 4);
    std::memcpy(s.colors.ambient, m.ambientColor, 4);
    s.pixel = m.pixel;
    s.channel[0] = m.channel[0], s.channel[1] = m.channel[1];
    if (m.hasFog && m.fog.type) s.fogStart = m.fog.start, s.fogEnd = m.fog.end, s.fogRound = m.fog.adjust;
}

} // namespace viewer
