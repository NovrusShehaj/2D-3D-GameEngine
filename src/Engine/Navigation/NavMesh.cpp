#include "NavMeshInternal.hpp"
#include <DetourAlloc.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <Recast.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
namespace Engine::Navigation {
namespace {
constexpr int kMaxNodes = 4096, kMaxPathPolys = 1024;
bool Finite(float v) { return std::isfinite(v); }
void ValidateConfigOrThrow(const NavMeshConfig &c) {
    const float values[] = {c.tileSize,
                            c.cellSize,
                            c.cellHeight,
                            c.agentHeight,
                            c.agentRadius,
                            c.agentMaxClimb,
                            c.agentMaxSlopeDegrees,
                            c.regionMinSize,
                            c.regionMergeSize,
                            c.maxEdgeLength,
                            c.maxSimplificationError,
                            c.detailSampleDistance,
                            c.detailSampleMaxError};
    for (float v : values)
        if (!Finite(v) || v < 0)
            throw std::invalid_argument("invalid navigation configuration");
    const float cells = c.tileSize / c.cellSize;
    if (c.cellSize < .05f || c.cellSize > 2 || c.cellHeight < .05f || c.cellHeight > 2 ||
        c.tileSize < 4 || c.tileSize > 512 || std::abs(cells - std::round(cells)) > 1e-3f ||
        cells > 1024 || c.agentHeight < c.cellHeight * 3 || c.agentRadius <= 0 ||
        c.agentMaxSlopeDegrees >= 89 || c.maxTiles < 1 || c.maxTiles > 4096 ||
        c.maxPolysPerTile < 16 || c.maxPolysPerTile > 16384)
        throw std::invalid_argument("invalid navigation configuration");
    int tileBits = 0, polyBits = 0;
    while ((1 << tileBits) < c.maxTiles)
        ++tileBits;
    while ((1 << polyBits) < c.maxPolysPerTile)
        ++polyBits;
    if (tileBits + polyBits > 22) // Detour 32-bit references keep >= 10 salt bits
        throw std::invalid_argument("navigation tile/polygon capacity too large");
}
struct Context final : rcContext {
    std::string error;
    Context() : rcContext(true) {}
    void doLog(const rcLogCategory category, const char *message, const int) override {
        if (category == RC_LOG_ERROR && error.empty())
            error = message;
    }
};
template <class T, void (*Free)(T *)> struct Owned {
    T *value = nullptr;
    explicit Owned(T *v) : value(v) {
        if (!value)
            throw std::bad_alloc();
    }
    ~Owned() { Free(value); }
    Owned(const Owned &) = delete;
    Owned &operator=(const Owned &) = delete;
    T &operator*() const { return *value; }
};
std::uint16_t Flags(std::uint8_t area) {
    return static_cast<std::uint16_t>(1u | (area >= 1 && area <= 15 ? (1u << area) : 0u));
}
void Apply(dtQueryFilter &out, const QueryFilter &in) {
    if (in.excludedAreas & ~std::uint64_t(0xfffe))
        throw std::invalid_argument("only areas 1..15 can be excluded");
    for (int i = 0; i < 64; ++i) {
        const float cost = in.areaCost[static_cast<std::size_t>(i)];
        if (!Finite(cost) || cost < .01f || cost > 1e6f)
            throw std::invalid_argument("invalid navigation area cost");
        out.setAreaCost(i, cost);
    }
    out.setIncludeFlags(1);
    out.setExcludeFlags(static_cast<unsigned short>(in.excludedAreas & 0xfffe));
}
thread_local std::uint32_t *randomState = nullptr;
float NextRandom() {
    auto &s = *randomState;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) / 16777216.0f;
}
} // namespace
void Validate(const NavMeshConfig &config) { ValidateConfigOrThrow(config); }
NavTile::~NavTile() { dtFree(m_Data); }
std::size_t NavTile::GetBytes() const noexcept { return static_cast<std::size_t>(m_Size); }
struct TileBuilder {
    static BuildResult Build(const NavMeshConfig &c, TileKey key, const TileGeometry &g) {
        const auto start = std::chrono::steady_clock::now();
        BuildResult result;
        const auto finish = [&] {
            result.milliseconds =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            return result;
        };
        try {
            ValidateConfigOrThrow(c);
            if (g.vertices.size() > 2000000 || g.indices.size() > 6000000 ||
                g.indices.size() % 3 != 0 || g.areaVolumes.size() > 1024 ||
                (!g.triangleAreas.empty() && g.triangleAreas.size() * 3 != g.indices.size()) ||
                std::abs(key.x) > 1000000 || std::abs(key.z) > 1000000)
                throw std::invalid_argument("invalid navigation geometry");
            for (auto v : g.vertices)
                if (!IsFinite(v) || std::abs(v.x) > 1e7f || std::abs(v.y) > 1e6f ||
                    std::abs(v.z) > 1e7f)
                    throw std::invalid_argument("invalid navigation vertex");
            for (auto i : g.indices)
                if (i >= g.vertices.size())
                    throw std::invalid_argument("navigation index out of range");
            for (auto a : g.triangleAreas)
                if (a > kMaxArea)
                    throw std::invalid_argument("invalid navigation area");
            for (const auto &v : g.areaVolumes)
                if (v.polygon.size() < 3 || v.polygon.size() > 64 || v.area > kMaxArea ||
                    !Finite(v.minY) || !Finite(v.maxY) || v.minY > v.maxY)
                    throw std::invalid_argument("invalid navigation area volume");
            if (g.indices.empty()) {
                result.empty = true;
                return finish();
            }
            rcConfig cfg{};
            cfg.cs = c.cellSize;
            cfg.ch = c.cellHeight;
            cfg.walkableSlopeAngle = c.agentMaxSlopeDegrees;
            cfg.walkableHeight = static_cast<int>(std::ceil(c.agentHeight / c.cellHeight));
            cfg.walkableClimb = static_cast<int>(std::floor(c.agentMaxClimb / c.cellHeight));
            cfg.walkableRadius = static_cast<int>(std::ceil(c.agentRadius / c.cellSize));
            cfg.maxEdgeLen = static_cast<int>(c.maxEdgeLength / c.cellSize);
            cfg.maxSimplificationError = c.maxSimplificationError;
            cfg.minRegionArea = static_cast<int>(c.regionMinSize * c.regionMinSize);
            cfg.mergeRegionArea = static_cast<int>(c.regionMergeSize * c.regionMergeSize);
            cfg.maxVertsPerPoly = 6;
            cfg.tileSize = static_cast<int>(std::lround(c.tileSize / c.cellSize));
            cfg.borderSize = cfg.walkableRadius + 3;
            cfg.width = cfg.tileSize + cfg.borderSize * 2;
            cfg.height = cfg.tileSize + cfg.borderSize * 2;
            cfg.detailSampleDist =
                c.detailSampleDistance < .9f ? 0 : c.cellSize * c.detailSampleDistance;
            cfg.detailSampleMaxError = c.cellHeight * c.detailSampleMaxError;
            float minY = 1e30f, maxY = -1e30f;
            for (auto v : g.vertices) {
                minY = std::min(minY, v.y);
                maxY = std::max(maxY, v.y);
            }
            const float border = static_cast<float>(cfg.borderSize) * c.cellSize;
            cfg.bmin[0] = static_cast<float>(key.x) * c.tileSize - border;
            cfg.bmin[1] = minY - 1;
            cfg.bmin[2] = static_cast<float>(key.z) * c.tileSize - border;
            cfg.bmax[0] = static_cast<float>(key.x + 1) * c.tileSize + border;
            cfg.bmax[1] = maxY + c.agentHeight + 1;
            cfg.bmax[2] = static_cast<float>(key.z + 1) * c.tileSize + border;
            Context ctx;
            std::vector<float> verts;
            verts.reserve(g.vertices.size() * 3);
            for (auto v : g.vertices)
                verts.insert(verts.end(), {v.x, v.y, v.z});
            std::vector<int> tris(g.indices.begin(), g.indices.end());
            const int nverts = static_cast<int>(g.vertices.size()),
                      ntris = static_cast<int>(g.indices.size() / 3);
            Owned<rcHeightfield, rcFreeHeightField> solid(rcAllocHeightfield());
            if (!rcCreateHeightfield(&ctx, *solid, cfg.width, cfg.height, cfg.bmin, cfg.bmax,
                                     cfg.cs, cfg.ch))
                throw std::runtime_error("heightfield: " + ctx.error);
            std::vector<unsigned char> areas(static_cast<std::size_t>(ntris), 0);
            rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, verts.data(), nverts, tris.data(),
                                    ntris, areas.data());
            for (std::size_t i = 0; i < areas.size(); ++i)
                if (areas[i] == RC_WALKABLE_AREA)
                    areas[i] = g.triangleAreas.empty() ? kGroundArea : g.triangleAreas[i];
            if (!rcRasterizeTriangles(&ctx, verts.data(), nverts, tris.data(), areas.data(), ntris,
                                      *solid, cfg.walkableClimb))
                throw std::runtime_error("rasterize: " + ctx.error);
            rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *solid);
            rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid);
            rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *solid);
            Owned<rcCompactHeightfield, rcFreeCompactHeightfield> chf(rcAllocCompactHeightfield());
            if (!rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid,
                                           *chf))
                throw std::runtime_error("compact heightfield: " + ctx.error);
            if (!rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf))
                throw std::runtime_error("erode: " + ctx.error);
            for (const auto &v : g.areaVolumes) {
                std::vector<float> poly;
                for (auto p : v.polygon) {
                    if (!Finite(p.x) || !Finite(p.y))
                        throw std::invalid_argument("invalid navigation area volume");
                    poly.insert(poly.end(), {p.x, v.minY, p.y});
                }
                rcMarkConvexPolyArea(&ctx, poly.data(), static_cast<int>(v.polygon.size()), v.minY,
                                     v.maxY, v.area, *chf);
            }
            if (!rcBuildDistanceField(&ctx, *chf) ||
                !rcBuildRegions(&ctx, *chf, cfg.borderSize, cfg.minRegionArea, cfg.mergeRegionArea))
                throw std::runtime_error("regions: " + ctx.error);
            Owned<rcContourSet, rcFreeContourSet> cset(rcAllocContourSet());
            if (!rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset))
                throw std::runtime_error("contours: " + ctx.error);
            if (cset.value->nconts == 0) {
                result.empty = true;
                return finish();
            }
            Owned<rcPolyMesh, rcFreePolyMesh> pmesh(rcAllocPolyMesh());
            if (!rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh))
                throw std::runtime_error("poly mesh: " + ctx.error);
            Owned<rcPolyMeshDetail, rcFreePolyMeshDetail> dmesh(rcAllocPolyMeshDetail());
            if (!rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist,
                                       cfg.detailSampleMaxError, *dmesh))
                throw std::runtime_error("detail mesh: " + ctx.error);
            auto &pm = *pmesh;
            if (pm.npolys == 0) {
                result.empty = true;
                return finish();
            }
            if (pm.npolys > c.maxPolysPerTile)
                throw std::runtime_error("navigation tile polygon capacity exceeded");
            for (int i = 0; i < pm.npolys; ++i)
                pm.flags[i] = Flags(pm.areas[i]);
            dtNavMeshCreateParams params{};
            params.verts = pm.verts;
            params.vertCount = pm.nverts;
            params.polys = pm.polys;
            params.polyAreas = pm.areas;
            params.polyFlags = pm.flags;
            params.polyCount = pm.npolys;
            params.nvp = pm.nvp;
            params.detailMeshes = dmesh.value->meshes;
            params.detailVerts = dmesh.value->verts;
            params.detailVertsCount = dmesh.value->nverts;
            params.detailTris = dmesh.value->tris;
            params.detailTriCount = dmesh.value->ntris;
            params.walkableHeight = c.agentHeight;
            params.walkableRadius = c.agentRadius;
            params.walkableClimb = c.agentMaxClimb;
            params.tileX = key.x;
            params.tileY = key.z;
            params.tileLayer = 0;
            std::memcpy(params.bmin, pm.bmin, sizeof(params.bmin));
            std::memcpy(params.bmax, pm.bmax, sizeof(params.bmax));
            params.cs = cfg.cs;
            params.ch = cfg.ch;
            params.buildBvTree = true;
            unsigned char *data = nullptr;
            int size = 0;
            if (!dtCreateNavMeshData(&params, &data, &size))
                throw std::runtime_error("Detour tile data creation failed");
            std::shared_ptr<NavTile> tile(new NavTile);
            tile->m_Key = key;
            tile->m_Data = data;
            tile->m_Size = size;
            tile->m_Polygons = static_cast<std::size_t>(pm.npolys);
            result.tile = std::move(tile);
        } catch (const std::bad_alloc &) {
            result.error = "navigation build out of memory";
        } catch (const std::exception &e) {
            result.error = e.what();
        }
        return finish();
    }
};
BuildResult BuildTile(const NavMeshConfig &config, TileKey key, const TileGeometry &geometry) {
    return TileBuilder::Build(config, key, geometry);
}
NavMesh::NavMesh(NavMeshConfig config) : m_Impl(std::make_unique<Impl>()) {
    ValidateConfigOrThrow(config);
    auto &p = *m_Impl;
    p.config = config;
    p.mesh = dtAllocNavMesh();
    p.query = dtAllocNavMeshQuery();
    if (!p.mesh || !p.query)
        throw std::bad_alloc();
    dtNavMeshParams params{};
    params.orig[0] = params.orig[1] = params.orig[2] = 0;
    params.tileWidth = params.tileHeight = config.tileSize;
    params.maxTiles = config.maxTiles;
    params.maxPolys = config.maxPolysPerTile;
    if (dtStatusFailed(p.mesh->init(&params)) || dtStatusFailed(p.query->init(p.mesh, kMaxNodes)))
        throw std::runtime_error("Detour navigation mesh initialization failed");
}
NavMesh::~NavMesh() = default;
const NavMeshConfig &NavMesh::GetConfig() const noexcept { return m_Impl->config; }
bool NavMesh::AddTile(const std::shared_ptr<const NavTile> &tile) {
    if (!tile || !tile->m_Data || tile->m_Size <= 0)
        throw std::invalid_argument("null navigation tile");
    auto &p = *m_Impl;
    const auto *header = reinterpret_cast<const dtMeshHeader *>(tile->m_Data);
    if (header->magic != DT_NAVMESH_MAGIC || header->version != DT_NAVMESH_VERSION ||
        header->x != tile->m_Key.x || header->y != tile->m_Key.z ||
        header->polyCount > p.config.maxPolysPerTile ||
        std::abs(header->walkableRadius - p.config.agentRadius) > 1e-4f ||
        std::abs(header->walkableHeight - p.config.agentHeight) > 1e-4f ||
        std::abs(header->bvQuantFactor - 1.0f / p.config.cellSize) > 1e-3f)
        return false;
    RemoveTile(tile->m_Key);
    auto *copy = static_cast<unsigned char *>(
        dtAlloc(static_cast<std::size_t>(tile->m_Size), DT_ALLOC_PERM));
    if (!copy)
        throw std::bad_alloc();
    std::memcpy(copy, tile->m_Data, static_cast<std::size_t>(tile->m_Size));
    dtTileRef ref = 0;
    if (dtStatusFailed(p.mesh->addTile(copy, tile->m_Size, DT_TILE_FREE_DATA, 0, &ref))) {
        dtFree(copy);
        return false;
    }
    p.tiles[tile->m_Key] = {ref, tile->GetBytes()};
    p.bytes += tile->GetBytes();
    p.polygons += tile->GetPolygonCount();
    ++p.generation;
    return true;
}
bool NavMesh::RemoveTile(TileKey key) {
    auto &p = *m_Impl;
    auto it = p.tiles.find(key);
    if (it == p.tiles.end())
        return false;
    const auto *tile = p.mesh->getTileByRef(it->second.first);
    const auto polys = tile && tile->header ? static_cast<std::size_t>(tile->header->polyCount) : 0;
    if (dtStatusFailed(p.mesh->removeTile(it->second.first, nullptr, nullptr)))
        throw std::logic_error("Detour tile removal failed");
    p.bytes -= it->second.second;
    p.polygons -= polys;
    p.tiles.erase(it);
    ++p.generation;
    return true;
}
bool NavMesh::HasTile(TileKey key) const { return m_Impl->tiles.count(key) != 0; }
std::vector<TileKey> NavMesh::GetTiles() const {
    std::vector<TileKey> out;
    for (const auto &[key, value] : m_Impl->tiles) {
        (void)value;
        out.push_back(key);
    }
    return out;
}
std::size_t NavMesh::GetTileCount() const noexcept { return m_Impl->tiles.size(); }
std::size_t NavMesh::GetTileBytes() const noexcept { return m_Impl->bytes; }
std::size_t NavMesh::GetPolygonCount() const noexcept { return m_Impl->polygons; }
std::uint64_t NavMesh::GetGeneration() const noexcept { return m_Impl->generation; }
TileKey NavMesh::TileAt(Vec3 p) const {
    if (!IsFinite(p))
        throw std::invalid_argument("invalid navigation position");
    return {static_cast<std::int32_t>(std::floor(p.x / m_Impl->config.tileSize)),
            static_cast<std::int32_t>(std::floor(p.z / m_Impl->config.tileSize))};
}
NearestPoint NavMesh::FindNearest(Vec3 position, Vec3 extents, const QueryFilter &filter) const {
    if (!IsFinite(position) || !IsFinite(extents) || extents.x <= 0 || extents.y <= 0 ||
        extents.z <= 0)
        throw std::invalid_argument("invalid navigation query");
    dtQueryFilter f;
    Apply(f, filter);
    const float c[] = {position.x, position.y, position.z}, e[] = {extents.x, extents.y, extents.z};
    dtPolyRef ref = 0;
    float out[3]{};
    NearestPoint result;
    if (dtStatusSucceed(m_Impl->query->findNearestPoly(c, e, &f, &ref, out)) && ref) {
        result.found = true;
        result.position = {out[0], out[1], out[2]};
        m_Impl->mesh->getPolyArea(ref, &result.area);
    }
    return result;
}
Path NavMesh::FindPath(Vec3 start, Vec3 end, const QueryFilter &filter, Vec3 extents,
                       std::size_t maxPoints) const {
    Path path;
    if (!IsFinite(start) || !IsFinite(end) || !IsFinite(extents) || extents.x <= 0 ||
        extents.y <= 0 || extents.z <= 0 || maxPoints < 2 || maxPoints > 4096) {
        path.status = PathStatus::Invalid;
        return path;
    }
    dtQueryFilter f;
    Apply(f, filter);
    auto &q = *m_Impl->query;
    const float s[] = {start.x, start.y, start.z}, t[] = {end.x, end.y, end.z},
                e[] = {extents.x, extents.y, extents.z};
    dtPolyRef startRef = 0, endRef = 0;
    float sp[3]{}, ep[3]{};
    if (dtStatusFailed(q.findNearestPoly(s, e, &f, &startRef, sp)) || !startRef)
        return path;
    bool offMesh = !(dtStatusSucceed(q.findNearestPoly(t, e, &f, &endRef, ep)) && endRef);
    if (offMesh) {
        // Target outside resident tiles (e.g. an unloaded streaming cell): plan
        // to the closest resident polygon within two tiles and report Partial.
        const float wide = m_Impl->config.tileSize * 2;
        const float we[] = {wide, std::max(extents.y, 50.0f), wide};
        if (dtStatusFailed(q.findNearestPoly(t, we, &f, &endRef, ep)) || !endRef)
            return path;
    }
    std::vector<dtPolyRef> polys(kMaxPathPolys);
    int count = 0;
    const auto status =
        q.findPath(startRef, endRef, sp, ep, &f, polys.data(), &count, kMaxPathPolys);
    if (dtStatusFailed(status) || count == 0)
        return path;
    float target[3]{ep[0], ep[1], ep[2]};
    const bool partial = offMesh || dtStatusDetail(status, DT_PARTIAL_RESULT) ||
                         polys[static_cast<std::size_t>(count - 1)] != endRef;
    if (partial) {
        bool over = false;
        q.closestPointOnPoly(polys[static_cast<std::size_t>(count - 1)], ep, target, &over);
    }
    std::vector<float> straight(maxPoints * 3);
    std::vector<unsigned char> flags(maxPoints);
    std::vector<dtPolyRef> refs(maxPoints);
    int n = 0;
    if (dtStatusFailed(q.findStraightPath(
            sp, target, polys.data(), count, straight.data(), flags.data(), refs.data(), &n,
            static_cast<int>(maxPoints), DT_STRAIGHTPATH_AREA_CROSSINGS)) ||
        n == 0)
        return path;
    for (int i = 0; i < n; ++i) {
        const auto k = static_cast<std::size_t>(i) * 3;
        const Vec3 point{straight[k], straight[k + 1], straight[k + 2]};
        if (!path.points.empty())
            path.length += Length(point - path.points.back());
        path.points.push_back(point);
        unsigned char area = kGroundArea;
        if (refs[static_cast<std::size_t>(i)])
            m_Impl->mesh->getPolyArea(refs[static_cast<std::size_t>(i)], &area);
        path.areas.push_back(area);
    }
    path.status = partial ? PathStatus::Partial : PathStatus::Complete;
    return path;
}
RayHit NavMesh::Raycast(Vec3 start, Vec3 end, const QueryFilter &filter) const {
    if (!IsFinite(start) || !IsFinite(end))
        throw std::invalid_argument("invalid navigation ray");
    dtQueryFilter f;
    Apply(f, filter);
    auto &q = *m_Impl->query;
    const float s[] = {start.x, start.y, start.z}, t[] = {end.x, end.y, end.z}, e[] = {.5f, 2, .5f};
    dtPolyRef ref = 0;
    float sp[3]{};
    RayHit hit;
    if (dtStatusFailed(q.findNearestPoly(s, e, &f, &ref, sp)) || !ref) {
        hit.blocked = true;
        hit.fraction = 0;
        return hit;
    }
    float fraction = 0, normal[3]{};
    dtPolyRef visited[256];
    int count = 0;
    if (dtStatusFailed(q.raycast(ref, sp, t, &f, &fraction, normal, visited, &count, 256))) {
        hit.blocked = true;
        hit.fraction = 0;
        return hit;
    }
    if (fraction <= 1) {
        hit.blocked = true;
        hit.fraction = fraction;
        hit.normal = {normal[0], normal[1], normal[2]};
    }
    return hit;
}
NearestPoint NavMesh::RandomPoint(std::uint32_t &seed, const QueryFilter &filter) const {
    dtQueryFilter f;
    Apply(f, filter);
    if (seed == 0)
        seed = 0x9e3779b9u;
    randomState = &seed;
    dtPolyRef ref = 0;
    float pt[3]{};
    NearestPoint result;
    const auto status = m_Impl->query->findRandomPoint(&f, NextRandom, &ref, pt);
    randomState = nullptr;
    if (dtStatusSucceed(status) && ref) {
        result.found = true;
        result.position = {pt[0], pt[1], pt[2]};
        m_Impl->mesh->getPolyArea(ref, &result.area);
    }
    return result;
}
std::vector<DebugLine3D> NavMesh::DebugDraw() const {
    std::vector<DebugLine3D> lines;
    const auto &mesh = *static_cast<const dtNavMesh *>(m_Impl->mesh);
    for (int t = 0; t < mesh.getMaxTiles(); ++t) {
        const auto *tile = mesh.getTile(t);
        if (!tile || !tile->header)
            continue;
        for (int i = 0; i < tile->header->polyCount; ++i) {
            const auto &poly = tile->polys[i];
            if (poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION)
                continue;
            const auto area = poly.getArea();
            const Vec3 color =
                area == kGroundArea ? Vec3{.1f, .8f, .9f} : Vec3{.9f, .6f + .02f * area, .1f};
            for (int j = 0; j < poly.vertCount; ++j) {
                const float *a = &tile->verts[poly.verts[j] * 3];
                const float *b = &tile->verts[poly.verts[(j + 1) % poly.vertCount] * 3];
                lines.push_back({{a[0], a[1] + .05f, a[2]},
                                 {b[0], b[1] + .05f, b[2]},
                                 poly.neis[j] == 0 ? Vec3{1, 1, 1} : color});
            }
        }
    }
    return lines;
}
} // namespace Engine::Navigation
