#include "Engine/Core/Application.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render3D/Renderer3D.hpp"
#include "Engine/World/WorldStreaming.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
using namespace Engine;
namespace {
Config Configuration(bool scripted) {
    Config c;
    c.title = "Streamed terrain | WASD fly, Escape exit";
    c.width = 960;
    c.height = 540;
    c.vsync = false;
    c.frameLimiter = !scripted;
    c.frameLimitRate = 60;
    return c;
}
struct GpuCell {
    Physics3D::World *physics = nullptr;
    Physics3D::BodyId body = 0;
    std::vector<std::unique_ptr<Render3D::Model>> terrain;
    std::unique_ptr<Render3D::Model> prop, aggregate;
    Vec3 position;
    std::size_t lod = 0;
    World::HierarchicalLod hlod;
    ~GpuCell() {
        if (physics && body)
            physics->RemoveBody(body);
    }
};
class Demo final : public Application {
  public:
    Demo(std::string archive, int frames, bool verify, std::string capture)
        : Application(Configuration(frames > 0)), m_ArchivePath(std::move(archive)),
          m_Frames(frames), m_Verify(verify), m_Capture(std::move(capture)) {}
    void Initialize() override {
        try {
            m_Archive = std::make_shared<Assets::PackedArchive>(m_ArchivePath);
            m_Jobs = std::make_unique<Jobs::JobSystem>(2);
            m_Physics = std::make_unique<Physics3D::World>();
            m_Renderer = std::make_unique<Render3D::Renderer3D>(640, 360);
            m_Camera.aspect = 640.0f / 360;
            m_Camera.farPlane = 250;
            World::StreamingBackend backend;
            backend.upload = [&](World::CellKey, const std::shared_ptr<const World::CellPayload> &p,
                                 Vec3 position) {
                auto cell = std::make_shared<GpuCell>();
                cell->position = position;
                cell->physics = m_Physics.get();
                for (const auto &data : p->terrainLods)
                    cell->terrain.push_back(std::make_unique<Render3D::Model>(data));
                cell->prop = std::make_unique<Render3D::Model>(p->detailedProp);
                if (!p->aggregateProps.meshes.empty())
                    cell->aggregate = std::make_unique<Render3D::Model>(p->aggregateProps);
                Physics3D::BodyDesc b;
                b.shape.kind = Physics3D::Shape::Kind::HeightField;
                b.shape.heightSamples = std::uint32_t(p->terrain.samples);
                b.shape.heightSpacing = p->terrain.spacing;
                b.shape.heights = p->terrain.heights;
                b.pose.position = position;
                cell->body = m_Physics->AddBody(b);
                return World::CellResource{cell, p->gpuBytes + p->terrain.heights.size() * 4};
            };
            backend.rebase = [&](Vec3 delta) {
                m_Physics->Rebase(delta);
                for (auto &r : m_Stream->GetResidentCells())
                    static_cast<GpuCell *>(r.resource->owner.get())->position += -delta;
            };
            m_Stream =
                std::make_unique<World::WorldStreamer>(m_Archive, *m_Jobs, std::move(backend));
            m_Settings.shadowResolution = 512;
            m_Settings.shadowBias = .0015f;
            m_Settings.shadowSlopeBias = .006f;
            m_Settings.bloom = false;
            m_Settings.fxaa = true;
            if (!m_Capture.empty())
                std::filesystem::create_directories(m_Capture);
            std::cout << "archive_bytes=" << m_Archive->GetSize()
                      << " memory_ceiling=134217728 streaming_budget_ms=2\n";
        } catch (...) {
            // Release context-bound resources before Application closes the window.
            m_Stream.reset();
            m_Jobs.reset();
            m_Renderer.reset();
            m_Physics.reset();
            std::cerr << "initialization cleanup GPU="
                      << Render::RenderDevice::GetLiveResourceCount() << '\n';
            throw;
        }
    }
    void ProcessInput(float dt) override {
        const auto &k = GetInputSystem().GetKeyboard();
        if (k.IsKeyJustPressed(Key::Escape))
            Close();
        if (m_Frames == 0) {
            m_Observer.x +=
                (k.IsKeyPressed(Key::D) ? 40 * dt : 0) - (k.IsKeyPressed(Key::A) ? 40 * dt : 0);
            m_Observer.z +=
                (k.IsKeyPressed(Key::S) ? 40 * dt : 0) - (k.IsKeyPressed(Key::W) ? 40 * dt : 0);
        }
    }
    void FixedUpdate(float) override { m_Physics->Step(); }
    void Update(float) override {
        if (m_Frames > 0) {
            m_Observer.x = 1024 + double(m_Frame) * 2;
            m_Observer.z = 1024 + std::sin(double(m_Frame) * .012) * 96;
        }
        m_Stats = m_Stream->Update({{m_Observer, 56, 88}});
        m_PeakBytes = std::max(m_PeakBytes, m_Stats.residentBytes + m_Stats.reservedBytes);
        m_PeakMs = std::max(m_PeakMs, m_Stats.mainThreadMilliseconds);
        if (m_Stats.failures)
            throw std::runtime_error(m_Stream->GetLastError());
        if (m_Stats.residentBytes + m_Stats.reservedBytes > 128u * 1024u * 1024u)
            throw std::runtime_error("streamed memory ceiling exceeded");
        if (m_Verify && m_Stats.mainThreadMilliseconds > 2)
            throw std::runtime_error("streaming hitch budget exceeded: " +
                                     std::to_string(m_Stats.mainThreadMilliseconds));
        if (m_Frames > 0 && m_Frame >= m_Frames)
            Close();
    }
    void Render() override {
        auto local = m_Observer.RelativeTo(m_Stream->GetOrigin());
        m_Camera.position = local + Vec3{0, 18 + 12 * std::sin(float(m_Frame) * .01f), 0};
        m_Camera.target = local + Vec3{35, 0, 15};
        std::vector<Render3D::Instance> draws;
        std::size_t nearCells = 0, farCells = 0;
        const auto append = [&](std::vector<Render3D::Instance> v) {
            draws.insert(draws.end(), v.begin(), v.end());
        };
        for (const auto &r : m_Stream->GetResidentCells()) {
            auto &cell = *static_cast<GpuCell *>(r.resource->owner.get());
            const auto distance = Length(cell.position + Vec3{16, 0, 16} - m_Camera.position);
            cell.lod = World::SelectLod(r.payload->lodErrors, distance, m_Camera.verticalFov, 360,
                                        2, cell.lod);
            ++m_LodFrames[cell.lod];
            append(cell.terrain[cell.lod]->Instances(TRS(cell.position)));
            if (cell.hlod.Update(distance) && cell.aggregate) {
                ++farCells;
                append(cell.aggregate->Instances(TRS(cell.position)));
            } else {
                ++nearCells;
                for (auto p : r.payload->props)
                    append(cell.prop->Instances(TRS(cell.position + p)));
            }
        }
        m_SawNear = m_SawNear || nearCells > 0;
        m_SawFar = m_SawFar || farCells > 0;
        const auto render = m_Renderer->Render(m_Camera, draws, {}, m_Settings);
        m_Renderer->Present(int(GetFramebufferWidth()), int(GetFramebufferHeight()));
        if (m_Frame % 120 == 0)
            std::cout << "frame=" << m_Frame << " loaded=" << m_Stats.loads
                      << " resident=" << m_Stats.residentCells
                      << " bytes=" << m_Stats.residentBytes + m_Stats.reservedBytes
                      << " stream_ms=" << m_Stats.mainThreadMilliseconds << " near=" << nearCells
                      << " hlod=" << farCells << " draws=" << render.drawCalls
                      << " triangles=" << render.triangles << " rebases=" << m_Stats.rebases
                      << '\n';
        if (!m_Capture.empty() && m_Frame % 6 == 0) {
            const auto rgba = m_Renderer->ReadPixels();
            std::ostringstream name;
            name << m_Capture << "/frame-" << std::setw(4) << std::setfill('0') << m_Frame / 6
                 << ".ppm";
            std::ofstream out(name.str(), std::ios::binary);
            out << "P6\n640 360\n255\n";
            for (int y = 359; y >= 0; --y)
                for (int x = 0; x < 640; ++x)
                    out.write(reinterpret_cast<const char *>(rgba.data() +
                                                             std::size_t((y * 640 + x) * 4)),
                              3);
            if (!out)
                throw std::runtime_error("frame capture failed");
        }
        ++m_Frame;
    }
    void Shutdown() override {
        const auto loaded = m_Stats.loads;
        const auto rebases = m_Stats.rebases;
        m_Stream->Shutdown();
        m_Stream.reset();
        m_Jobs->Shutdown();
        m_Renderer.reset();
        if (m_Physics->GetBodyCount() != 0 || Render::RenderDevice::GetLiveResourceCount() != 0)
            throw std::runtime_error("streamed resource leak");
        std::cout << "flythrough frames=" << m_Frame << " loads=" << loaded
                  << " rebases=" << rebases << " peak_bytes=" << m_PeakBytes
                  << " peak_stream_ms=" << m_PeakMs << " LOD=" << m_LodFrames[0] << ','
                  << m_LodFrames[1] << ',' << m_LodFrames[2] << " near=" << m_SawNear
                  << " HLOD=" << m_SawFar << " bodies=0 GPU=0\n";
        if (m_Verify && (!m_SawNear || !m_SawFar || loaded < 20 || rebases == 0))
            throw std::runtime_error("flythrough did not exercise streaming/HLOD/rebasing");
    }

  private:
    std::string m_ArchivePath;
    int m_Frames = 0, m_Frame = 0;
    bool m_Verify = false;
    std::string m_Capture;
    World::Position m_Observer{1024, 0, 1024};
    World::StreamingTelemetry m_Stats;
    std::shared_ptr<const Assets::PackedArchive> m_Archive;
    std::unique_ptr<Jobs::JobSystem> m_Jobs;
    std::unique_ptr<Physics3D::World> m_Physics;
    std::unique_ptr<World::WorldStreamer> m_Stream;
    std::unique_ptr<Render3D::Renderer3D> m_Renderer;
    Render3D::Camera3D m_Camera;
    Render3D::RenderSettings m_Settings;
    std::size_t m_PeakBytes = 0;
    double m_PeakMs = 0;
    std::array<std::uint64_t, 3> m_LodFrames{};
    bool m_SawNear = false, m_SawFar = false;
};
} // namespace
int main(int argc, char **argv) {
    try {
        std::string archive, capture;
        int frames = 0;
        bool verify = false;
        for (int i = 1; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--archive" && i + 1 < argc)
                archive = argv[++i];
            else if (a == "--frames" && i + 1 < argc)
                frames = std::stoi(argv[++i]);
            else if (a == "--capture" && i + 1 < argc)
                capture = argv[++i];
            else if (a == "--verify-budgets")
                verify = true;
            else
                throw std::invalid_argument("StreamingFlythrough --archive PACK [--frames N] "
                                            "[--verify-budgets] [--capture DIR]");
        }
        if (archive.empty() || frames < 0)
            throw std::invalid_argument("archive required and frames must be nonnegative");
        Demo demo(archive, frames, verify, capture);
        demo.Run();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
