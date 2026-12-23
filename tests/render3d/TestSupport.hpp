#pragma once
#include "Engine/Render3D/Renderer3D.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
inline int failures = 0;
#define CHECK3D(x)                                                                                 \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __FILE__ << ':' << __LINE__ << ": " #x "\n";                              \
        }                                                                                          \
    } while (false)
inline bool Near3D(float a, float b, float e = 0.0001f) { return std::abs(a - b) < e; }
inline Engine::Render3D::MeshData Quad3D() {
    Engine::Render3D::MeshData q;
    q.vertices.resize(4);
    q.vertices[0].position = {-1, -1, 0};
    q.vertices[1].position = {1, -1, 0};
    q.vertices[2].position = {1, 1, 0};
    q.vertices[3].position = {-1, 1, 0};
    q.vertices[0].uv = {0, 1};
    q.vertices[1].uv = {1, 1};
    q.vertices[2].uv = {1, 0};
    q.vertices[3].uv = {0, 0};
    for (auto &v : q.vertices) {
        v.normal = {0, 0, 1};
        q.bounds.Include(v.position);
    }
    q.indices = decltype(q.indices){0, 1, 2, 0, 2, 3};
    return q;
}
inline void SavePPM(const std::string &path, int w, int h, const std::vector<unsigned char> &rgba) {
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty())
        std::filesystem::create_directories(parent);
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << ' ' << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y)
        for (int x = 0; x < w; ++x) {
            const auto i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                            static_cast<std::size_t>(x)) *
                           4;
            out.write(reinterpret_cast<const char *>(rgba.data() + i), 3);
        }
    if (!out)
        throw std::runtime_error("cannot save reference evidence");
}
inline double Difference(const std::vector<unsigned char> &a, const std::vector<unsigned char> &b) {
    if (a.size() != b.size())
        return 1e9;
    double d = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        d += std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
    return d / static_cast<double>(a.size());
}
