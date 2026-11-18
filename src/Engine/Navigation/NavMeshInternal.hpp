#pragma once
// Private: shared by NavMesh.cpp and Crowd.cpp, never installed.
#include "Engine/Navigation/NavMesh.hpp"
#include <DetourNavMesh.h>
#include <DetourNavMeshQuery.h>
#include <map>
#include <utility>
namespace Engine::Navigation {
struct NavMesh::Impl {
    NavMeshConfig config;
    dtNavMesh *mesh = nullptr;
    dtNavMeshQuery *query = nullptr;
    std::map<TileKey, std::pair<dtTileRef, std::size_t>> tiles; // ref, bytes
    std::size_t bytes = 0, polygons = 0;
    std::uint64_t generation = 0;
    ~Impl() {
        dtFreeNavMeshQuery(query);
        dtFreeNavMesh(mesh);
    }
};
} // namespace Engine::Navigation
