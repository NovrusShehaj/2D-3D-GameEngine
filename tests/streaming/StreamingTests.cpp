#include "Engine/Physics3D/World.hpp"
#include "Engine/World/WorldStreaming.hpp"
#include <chrono>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
using namespace Engine;
using namespace Engine::World;
void Need(bool b, const char *s) {
    if (!b)
        throw std::runtime_error(s);
}
TerrainTile Tile(float h = 0) {
    TerrainTile t;
    t.samples = 33;
    t.heights.assign(33 * 33, h);
    return t;
}
struct Resource {
    Physics3D::World *physics = nullptr;
    Physics3D::BodyId body = 0;
    ~Resource() {
        if (physics && body)
            physics->RemoveBody(body);
    }
};
StreamingBackend Backend(Physics3D::World &physics) {
    return {[&physics](CellKey, const std::shared_ptr<const CellPayload> &p, Vec3 position) {
                auto r = std::make_shared<Resource>();
                r->physics = &physics;
                Physics3D::BodyDesc desc;
                desc.shape.kind = Physics3D::Shape::Kind::HeightField;
                desc.shape.heightSamples = std::uint32_t(p->terrain.samples);
                desc.shape.heightSpacing = p->terrain.spacing;
                desc.shape.heights = p->terrain.heights;
                desc.pose.position = position;
                r->body = physics.AddBody(desc);
                return CellResource{r, p->terrain.heights.size() * sizeof(float)};
            },
            [&physics](Vec3 d) { physics.Rebase(d); }};
}
void ArchiveChecks(const std::filesystem::path &root) {
    std::ofstream(root / "a.txt") << "alpha";
    std::ofstream(root / "b.txt") << "beta";
    const auto pack = root / "small.pack";
    Assets::PackedArchive::Cook(root, {{"b", "b.txt"}, {"a", "a.txt"}}, pack);
    Assets::PackedArchive reader(pack);
    const auto original = reader.Read("a");
    Need(std::string(original.begin(), original.end()) == "alpha", "archive content mismatch");
    bool rejected = false;
    try {
        reader.Read("a", 1);
    } catch (const std::exception &) {
        rejected = true;
    }
    Need(rejected, "archive read limit ignored");
    for (const auto &input : std::vector<Assets::CookInput>{{"../escape", "a.txt"},
                                                            {"/absolute", "a.txt"},
                                                            {"a", "../escape"},
                                                            {"a\\b", "a.txt"}}) {
        rejected = false;
        try {
            Assets::PackedArchive::Cook(root, {input}, pack);
        } catch (const std::exception &) {
            rejected = true;
        }
        Need(rejected && reader.Read("a") == original, "failed cook damaged archive");
    }
    Assets::PackedArchive::Cook(root, {{"a", "a.txt"}, {"b", "b.txt"}}, root / "second.pack");
    const auto read = [](const auto &path) {
        std::ifstream in(path, std::ios::binary);
        return std::vector<unsigned char>(std::istreambuf_iterator<char>(in), {});
    };
    const auto bytes = read(pack);
    Need(bytes == read(root / "second.pack"), "archive cooking not deterministic");
    std::size_t failures = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        auto corrupt = bytes;
        corrupt[i] ^= 255;
        std::ofstream file(root / "corrupt.pack", std::ios::binary);
        file.write(reinterpret_cast<const char *>(corrupt.data()), std::streamsize(corrupt.size()));
        file.close();
        try {
            Assets::PackedArchive bad(root / "corrupt.pack");
            for (const auto &e : bad.GetEntries())
                bad.Read(e.name);
        } catch (const std::exception &) {
            ++failures;
        }
    }
    Need(failures > bytes.size() / 2, "archive mutations not validated");
    for (std::size_t n = 0; n < bytes.size(); ++n) {
        std::ofstream file(root / "truncated.pack", std::ios::binary);
        file.write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(n));
        file.close();
        rejected = false;
        try {
            Assets::PackedArchive bad(root / "truncated.pack");
        } catch (const std::exception &) {
            rejected = true;
        }
        Need(rejected, "truncated archive accepted");
    }
    std::cout << "archive mutations=" << bytes.size() << " rejected=" << failures
              << " truncations=" << bytes.size() << '\n';
}
void NonAsciiArchiveChecks() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      std::filesystem::u8path(u8"world-stream-\u00e9\u00f1-\u4e16\u754c") /
                      std::to_string(stamp);
    std::filesystem::create_directories(root);
    const auto pack = root / std::filesystem::u8path(u8"w\u00f6rld.pack");
    const std::string entry = std::filesystem::u8path(u8"cells/\u00e9.bin").generic_u8string();
    Assets::PackedArchive::CookGenerated(
        pack, {entry}, [](const std::string &) { return std::vector<unsigned char>{1, 2, 3}; });
    const Assets::PackedArchive archive(pack);
    const auto bytes = archive.Read(entry);
    Need(bytes == std::vector<unsigned char>({1, 2, 3}), "non-ASCII archive entry mismatch");
    bool rejected = false;
    try {
        Assets::PackedArchive::CookGenerated(pack, {std::string("\xff")}, [](const std::string &) {
            return std::vector<unsigned char>{};
        });
    } catch (const std::exception &) {
        rejected = true;
    }
    Need(rejected, "invalid UTF-8 archive name accepted");
    std::filesystem::remove_all(root);
}
void TerrainChecks() {
    auto t = Tile();
    for (std::size_t z = 0; z < t.samples; ++z)
        for (std::size_t x = 0; x < t.samples; ++x)
            t.heights[z * t.samples + x] = float(x) * .1f + float(z) * .2f;
    Need(std::abs(t.Height(3.2f, 4.7f) - 1.26f) < .0001f, "terrain sample mismatch");
    auto a = t.Mesh(1), b = t.Mesh(4);
    Need(a.vertices.size() > b.vertices.size() && a.indices.size() > b.indices.size(),
         "LOD did not reduce geometry");
    Need(t.Error(4) < .00001f, "plane has nonzero LOD error");
    Need(SelectLod({{0}, {1}, {4}}, 10, 1, 720, 2) == 0, "near LOD wrong");
    Need(SelectLod({{0}, {1}, {4}}, 10000, 1, 720, 2) == 2, "far LOD wrong");
    HierarchicalLod h;
    Need(!h.Update(80) && h.Update(90) && h.Update(80) && !h.Update(70), "HLOD hysteresis wrong");
    auto bytes = CookCell(t, {{4, 1, 4}});
    auto d = DecodeCell(bytes);
    Need(d->terrain.heights == t.heights && d->terrainLods.size() == 3, "cook roundtrip mismatch");
    std::cout << "decoded cpu_bytes=" << d->cpuBytes << " gpu_bytes=" << d->gpuBytes << '\n';
    auto saved = bytes;
    unsigned rejected = 0;
    for (std::size_t i = 0; i < 16; ++i) {
        auto bad = saved;
        bad[i] = 255;
        try {
            DecodeCell(bad);
        } catch (const std::exception &) {
            ++rejected;
        }
    }
    Need(rejected > 8, "malformed cells not rejected");
    for (std::size_t i = 0; i < saved.size(); i += 113) {
        try {
            DecodeCell(
                std::vector<unsigned char>(saved.begin(), saved.begin() + std::ptrdiff_t(i)));
            throw std::runtime_error("truncated cell accepted");
        } catch (const std::runtime_error &e) {
            Need(std::string(e.what()) != "truncated cell accepted", "truncated cell accepted");
        }
    }
}
// P25: typed props and surfaces (cell format v2), plus v2 malformed input.
void TypedCellChecks() {
    TerrainTile t;
    t.samples = 17;
    t.spacing = 2;
    t.heights.assign(17 * 17, 1.5f);
    std::vector<Surface> surface(17 * 17, Surface::Grass);
    for (std::size_t x = 0; x < 17; ++x)
        surface[8 * 17 + x] = Surface::Road;
    const std::vector<CellProp> props{{PropKind::House, {8, 1.5f, 8}, .3f, {4, 3, 5}},
                                      {PropKind::Tower, {24, 1.5f, 24}, 0, {5, 20, 5}},
                                      {PropKind::Tree, {4, 1.5f, 28}, 0, {1.5f, 3, 1.5f}},
                                      {PropKind::Lamp, {16, 1.5f, 12}, 0, {.2f, 2.5f, .2f}}};
    const auto bytes = CookCell(t, props, surface);
    const auto p = DecodeCell(bytes);
    Need(p->version == 2 && p->typedProps.size() == 4 && p->props.size() == 4, "v2 props");
    Need(p->typedProps[1].kind == PropKind::Tower && p->typedProps[0].yaw == .3f, "v2 prop fields");
    Need(p->surface[8 * 17 + 3] == Surface::Road && p->surface[0] == Surface::Grass, "v2 surface");
    Need(p->detailedProp.meshes.size() == 1 && p->aggregateProps.meshes.size() == 1, "v2 meshes");
    Need(p->detailedProp.meshes[0].bounds.max.y > 41 && p->gpuBytes > 0, "v2 tower height");
    const auto &road = p->terrainLods[0].meshes[0].vertices;
    bool dark = false;
    for (const auto &v : road)
        dark = dark || (std::abs(v.position.z - 16) < .01f && v.color[1] < .2f);
    Need(dark, "road vertex colour");
    // Malformed v2 cells fail cleanly.
    auto bad = bytes;
    bad.pop_back();
    bool threw = false;
    try {
        DecodeCell(bad);
    } catch (const std::runtime_error &) {
        threw = true;
    }
    Need(threw, "truncated v2");
    for (std::size_t offset : {std::size_t(16), bytes.size() - 32, bytes.size() - 8}) {
        bad = bytes;
        bad[offset] = 0xff;
        bad[offset + 1] = 0xff;
        bad[offset + 2] = 0xff;
        bad[offset + 3] = 0x7f;
        threw = false;
        try {
            DecodeCell(bad);
        } catch (const std::runtime_error &) {
            threw = true;
        }
        Need(threw, "corrupt v2 field");
    }
    threw = false;
    try {
        CookCell(t, std::vector<CellProp>{{PropKind::House, {40, 0, 1}, 0, {1, 1, 1}}}, {});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    Need(threw, "prop outside cell rejected");
    Need(DecodeCell(CookCell(t, props, {}))->surface.size() == 17 * 17, "default surface");
    std::cout << "typed cell bytes=" << bytes.size() << " gpu=" << p->gpuBytes << '\n';
}
void PausedChurnChecks() {
    Physics3D::World world;
    Physics3D::BodyDesc body;
    std::deque<Physics3D::BodyId> live;
    float origin = 0;
    for (unsigned i = 0; i < 30000; ++i) {
        if (live.size() >= 12) {
            world.RemoveBody(live.front());
            live.pop_front();
        }
        const auto x = float(i) * 32;
        if (x - origin > 2048) {
            world.Rebase({1024, 0, 0});
            origin += 1024;
        }
        body.pose.position = {x - origin, 0, 64};
        live.push_back(world.AddBody(body));
        Need(world.GetBodyCount() == live.size(), "paused churn body leak");
    }
    Need(world.RayCast(world.GetPose(live.back()).position + Vec3{0, 3, 0}, {0, -6, 0}).body ==
             live.back(),
         "paused churn broadphase query failed");
    for (auto id : live)
        world.RemoveBody(id);
    Need(world.GetBodyCount() == 0, "paused churn failed teardown");
    std::cout << "paused streaming/rebase churn passed 30000 body loads without simulation steps\n";
}
void PhysicsChecks() {
    Physics3D::World w;
    Physics3D::BodyDesc terrain;
    terrain.shape.kind = Physics3D::Shape::Kind::HeightField;
    terrain.shape.heightSamples = 33;
    terrain.shape.heights.assign(33 * 33, 0);
    auto floor = w.AddBody(terrain);
    Physics3D::BodyDesc body;
    body.motion = Physics3D::Motion::Dynamic;
    body.pose.position = {4, 3, 4};
    auto id = w.AddBody(body);
    auto character = w.AddCharacter({{6, .95f, 6}, {}});
    for (int i = 0; i < 120; ++i)
        w.Step();
    const auto before = w.GetPose(id), cp = w.GetCharacterPose(character);
    Need(std::abs(before.position.y - .5f) < .04f, "heightfield collision failed");
    w.Rebase({1024, 0, 2048});
    Need(std::abs(w.GetPose(id).position.x - (before.position.x - 1024)) < .0001f,
         "physics rebase mismatch");
    Need(w.RayCast({-1020, 5, -2044}, {0, -10, 0}, ~0u, id).body == floor,
         "rebased ray missed heightfield");
    Need(w.IsCharacterGrounded(character), "rebase lost character ground");
    w.Step();
    Need(std::abs(w.GetCharacterPose(character).position.y - cp.position.y) < .02f,
         "rebase shifted character height");
    Position global{1e9 + .125, 0, -1e9 + .25};
    const auto local = global.RelativeTo({1e9, 0, -1e9});
    Need(local.x == .125f && local.z == .25f, "large coordinate precision lost");
}
int main(int argc, char **argv) {
    try {
        double seconds = 0;
        std::string existing;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--soak-seconds" && i + 1 < argc)
                seconds = std::stod(argv[++i]);
            else if (arg == "--archive" && i + 1 < argc)
                existing = argv[++i];
            else
                throw std::invalid_argument("StreamingTests [--soak-seconds N] [--archive PATH]");
        }
        TerrainChecks();
        TypedCellChecks();
        PhysicsChecks();
        PausedChurnChecks();
        const auto root =
            std::filesystem::temp_directory_path() /
            ("world-stream-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
        ArchiveChecks(root);
        NonAsciiArchiveChecks();
        auto file = existing.empty() ? root / "world.pack" : std::filesystem::path(existing);
        if (existing.empty()) {
            std::vector<std::string> names;
            for (int z = 0; z < 8; ++z)
                for (int x = 0; x < 64; ++x)
                    names.push_back(CellName({x, z}));
            Assets::PackedArchive::CookGenerated(file, std::move(names), [](const std::string &) {
                return CookCell(Tile(), {{4, 0, 4}});
            });
        }
        auto archive = std::make_shared<Assets::PackedArchive>(file);
        Jobs::JobSystem jobs(2);
        Physics3D::World physics;
        StreamingConfig config;
        config.maxX = existing.empty() ? 63 : 255;
        config.maxZ = existing.empty() ? 7 : 255;
        config.maxUploadBytes = 512u * 1024u;
        WorldStreamer streamer(archive, jobs, Backend(physics), config);
        const auto start = std::chrono::steady_clock::now();
        std::uint64_t frames = 0;
        double peak = 0;
        std::uint64_t lastLoads = 0;
        double nextReport = 0;
        std::size_t maxBodies = 0;
        const double duration = seconds > 0 ? seconds : 3;
        while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() <
               duration) {
            const auto t =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            // Repeated full-width traversal forces cancellation, unloading and origin shifts.
            const double x = seconds > 0 ? std::fmod(t * 80, config.maxX * 32.0)
                                         : std::fmod(double(frames) * 8, config.maxX * 32.0);
            const auto stats = streamer.Update({{{x, 2, 64}, 32, 64}});
            physics.Step();
            Need(stats.residentBytes + stats.reservedBytes <= config.memoryCeiling,
                 "streaming memory ceiling exceeded");
            Need(stats.failures == 0, "streaming decode/upload failure");
            Need(stats.residentCells == physics.GetBodyCount(), "physics residency leak");
            maxBodies = std::max(maxBodies, physics.GetBodyCount());
            peak = std::max(peak, stats.mainThreadMilliseconds);
            lastLoads = stats.loads;
            ++frames;
            if (seconds > 0 && t >= nextReport) {
                std::cout << "elapsed_seconds=" << t << " frames=" << frames
                          << " loads=" << stats.loads << " unloads=" << stats.unloads
                          << " resident=" << stats.residentCells
                          << " resident_bytes=" << stats.residentBytes
                          << " reserved_bytes=" << stats.reservedBytes
                          << " peak_bytes=" << stats.peakBytes << " max_stream_ms=" << peak
                          << " overruns=" << stats.budgetOverruns << std::endl;
                nextReport = t + 30;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(seconds > 0 ? 20 : 1));
        }
        Need(lastLoads > 0, "streaming never loaded cells");
        for (int i = 0; i < 10; ++i) {
            streamer.Update({});
            jobs.WaitIdle();
        }
        auto end = streamer.GetTelemetry();
        Need(end.residentCells == 0 && end.pendingCells == 0 && end.residentBytes == 0 &&
                 end.reservedBytes == 0 && physics.GetBodyCount() == 0,
             "unload leaked cells/bodies");
        streamer.Shutdown();
        Need(physics.GetBodyCount() == 0, "shutdown leaked physics");
        jobs.Shutdown();
        std::cout << "streaming passed frames=" << frames << " loads=" << lastLoads
                  << " max_resident=" << maxBodies << " max_stream_ms=" << peak
                  << " actual_seconds="
                  << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()
                  << '\n';
        if (seconds > 0)
            Need(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() >=
                     seconds,
                 "soak ended early");
        std::filesystem::remove_all(root);
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
