#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render3D/Renderer3D.hpp"
#include "Engine/Scene/Scene.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
using namespace Engine;
namespace {
Config Configuration() {
    Config c;
    c.title = "Physics + skeletal animation | WASD move, Space jump, F debug";
    c.width = 960;
    c.height = 540;
    c.vsync = false;
    c.frameLimiter = true;
    c.frameLimitRate = 60;
    return c;
}
Render3D::ModelData BoxModel() {
    Render3D::ModelData data;
    Render3D::MeshData mesh;
    const Vec3 p[] = {{-.5f, -.5f, -.5f}, {.5f, -.5f, -.5f}, {-.5f, .5f, -.5f}, {.5f, .5f, -.5f},
                      {-.5f, -.5f, .5f},  {.5f, -.5f, .5f},  {-.5f, .5f, .5f},  {.5f, .5f, .5f}};
    const unsigned faces[6][4] = {{1, 3, 7, 5}, {4, 6, 2, 0}, {2, 6, 7, 3},
                                  {0, 1, 5, 4}, {5, 7, 6, 4}, {0, 2, 3, 1}};
    const Vec3 normals[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (std::size_t f = 0; f < 6; ++f) {
        const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
        for (auto i : faces[f]) {
            Render3D::Vertex v;
            v.position = p[i];
            v.normal = normals[f];
            mesh.vertices.push_back(v);
        }
        mesh.indices.insert(mesh.indices.end(),
                            {start, start + 1, start + 2, start, start + 2, start + 3});
    }
    data.meshes.push_back(mesh);
    Render3D::Material m;
    m.baseColor = {.3f, .55f, .75f, 1};
    m.metallic = .1f;
    m.roughness = .6f;
    data.materials.push_back(m);
    return data;
}
class Demo final : public Application {
  public:
    Demo(int frames, std::string capture, bool crowd, bool nullAudio, bool root)
        : Application(Configuration()), m_Frames(frames), m_Capture(std::move(capture)),
          m_Crowd(crowd), m_NullAudio(nullAudio), m_RootMotion(root) {}
    void Initialize() override {
        m_Assets = std::make_unique<Assets::AssetManager>(nullptr, SAMPLE_ASSET_ROOT);
        std::string error;
        if (!Render3D::GltfLoader::Load(*m_Assets, "animation3d/humanoid.gltf", m_Data, error))
            throw std::runtime_error(error);
        m_Model = std::make_unique<Render3D::Model>(m_Data);
        m_Box = std::make_unique<Render3D::Model>(BoxModel());
        m_Renderer = std::make_unique<Render3D::Renderer3D>(640, 360);
        m_Camera.aspect = 640.0f / 360;
        m_Camera.farPlane = 80;
        m_Settings.shadowResolution = 512;
        m_World = std::make_unique<Physics3D::World>();
        AddBox({0, -.5f, 0}, {20, .5f, 20});
        if (!m_Crowd) {
            for (int i = 0; i < 6; ++i)
                AddBox({-3, .51f + static_cast<float>(i) * 1.01f, 0}, {.5f, .5f, .5f},
                       Physics3D::Motion::Dynamic);
            for (int i = 0; i < 6; ++i) {
                const float h = .15f * static_cast<float>(i + 1);
                AddBox({2 + .6f * static_cast<float>(i), h * .5f, 0}, {.3f, h * .5f, 2});
            }
            const float angle = .3f;
            AddBox({8, 1.75f, 0}, {3, .1f, 2}, Physics3D::Motion::Static,
                   {0, 0, std::sin(angle / 2), std::cos(angle / 2)});
        }
        m_Character = m_World->AddCharacter({{0, .95f, 0}, {}});
        m_CharacterEntity = m_Scene.CreateEntity();
        m_Scene.Add(m_CharacterEntity, Scene::Transform3D{});
        m_Bindings.push_back({m_Character, m_CharacterEntity});
        m_Machine = std::make_unique<Animation::SkeletalStateMachine>(
            m_Data.rig, m_Data.clips,
            std::vector<Animation::AnimationState>{{"idle", 0, true, 1}, {"walk", 1, true, 1}},
            std::vector<Animation::AnimationTransition>{
                {"idle", "walk", "speed", Animation::AnimationTransition::Comparison::Greater, .1f,
                 .15f, 0},
                {"walk", "idle", "speed", Animation::AnimationTransition::Comparison::Less, .1f,
                 .15f, 0}},
            "idle");
        if (m_RootMotion) {
            m_Machine->GetAnimator().Play(2);
            m_Machine->GetAnimator().SetRootMotion(1, true);
        }
        m_PreviousPose = m_CurrentPose = m_Machine->GetAnimator().GetPose();
        if (m_Crowd)
            for (int i = 0; i < 100; ++i) {
                auto a = std::make_unique<Animation::Animator>(m_Data.rig, m_Data.clips);
                a->Play(1);
                a->Update(static_cast<float>(i % 13) / 13);
                m_CrowdAnimators.push_back(std::move(a));
            }
        m_Audio = std::make_unique<Audio::AudioSystem>(m_NullAudio);
        m_Audio->SetVolume(Audio::Bus::Master, .04f);
        m_Tone = m_Assets->Load<Assets::AudioAsset>("audio/tone.wav");
        m_Voice = m_Audio->PlaySpatial(*m_Assets->Get(m_Tone), {{-3, 1, 0}, 1, 30, 1},
                                       Audio::Bus::SFX, true);
        if (!m_Capture.empty())
            std::filesystem::create_directories(m_Capture);
    }
    void ProcessInput(float) override {
        auto &k = GetInputSystem().GetKeyboard();
        m_Input = {(k.IsKeyPressed(Key::D) ? 2.0f : 0) - (k.IsKeyPressed(Key::A) ? 2.0f : 0), 0,
                   (k.IsKeyPressed(Key::S) ? 2.0f : 0) - (k.IsKeyPressed(Key::W) ? 2.0f : 0)};
        m_Jump = m_Jump || k.IsKeyJustPressed(Key::Space);
        if (k.IsKeyJustPressed(Key::F))
            m_Debug = !m_Debug;
        if (k.IsKeyJustPressed(Key::Escape))
            Close();
    }
    void FixedUpdate(float dt) override {
        m_PreviousPose = m_CurrentPose;
        Vec3 velocity = m_Input;
        if (m_Frames > 0 && !m_Crowd)
            velocity = {2, 0, 0};
        if (m_RootMotion) {
            m_Machine->GetAnimator().Update(dt);
            const auto delta = m_Machine->GetAnimator().GetRootMotionDelta();
            velocity = {delta.x / dt, 0, delta.z / dt};
        } else {
            m_Machine->SetParameter("speed", Length(velocity));
            m_Machine->Update(dt);
        }
        m_CurrentPose = m_Machine->GetAnimator().GetPose();
        m_World->SetCharacterInput(m_Character, velocity, m_Jump);
        m_Jump = false;
        m_World->Step();
        for (auto &a : m_CrowdAnimators)
            a->Update(dt);
        m_Audio->SetSpatial(m_Voice, {{-3, 1, 0}, 1, 30, 1});
        if (m_NullAudio)
            m_Audio->Mix(800);
        m_Audio->CollectFinished();
    }
    void Update(float) override {
        if (m_Frames > 0 && ++m_Frame >= m_Frames)
            Close();
    }
    void OnWindowEvent(const WindowEvent &e) override {
        if (m_Audio &&
            (e.type == WindowEventType::FocusLost || e.type == WindowEventType::FocusGained))
            m_Audio->SetFocused(e.type == WindowEventType::FocusGained);
    }
    void Render() override {
        m_World->SyncTransforms(m_Scene, m_Bindings, GetInterpolationAlpha());
        std::vector<Render3D::Instance> items;
        for (auto b : m_BoxEntities) {
            auto draw = m_Box->Instances(m_Scene.GetWorldTransform(b));
            items.insert(items.end(), draw.begin(), draw.end());
        }
        if (m_Crowd) {
            for (int i = 0; i < 100; ++i) {
                auto draw = m_Model->Instances(
                    TRS({(float(i % 10) - 4.5f) * 1.4f, 0, (float(i / 10) - 4.5f) * 1.4f}),
                    &m_CrowdAnimators[static_cast<std::size_t>(i)]->GetPose());
                items.insert(items.end(), draw.begin(), draw.end());
            }
            m_Camera.position = {17, 20, 24};
            m_Camera.target = {0, 1, 0};
        } else {
            const auto pose = Animation::BlendPoses(m_Data.rig, m_PreviousPose, m_CurrentPose,
                                                    GetInterpolationAlpha());
            const auto character = m_World->GetCharacterPose(m_Character, GetInterpolationAlpha());
            auto draw = m_Model->Instances(TRS(character.position - Vec3{0, .9f, 0}), &pose);
            items.insert(items.end(), draw.begin(), draw.end());
            m_Camera.target = character.position + Vec3{1, .4f, 0};
            m_Camera.position = character.position + Vec3{10, 7, 13};
        }
        m_Audio->SetListener(m_Camera.position, m_Camera.target - m_Camera.position);
        const auto stats =
            m_Renderer->Render(m_Camera, items, {}, m_Settings,
                               m_Debug ? m_World->DebugDraw() : std::vector<DebugLine3D>{});
        m_Renderer->Present(static_cast<int>(GetFramebufferWidth()),
                            static_cast<int>(GetFramebufferHeight()));
        if (m_Frame % 60 == 0)
            std::cout << "frame=" << m_Frame << " visible=" << stats.visible
                      << " skinned=" << stats.skinnedInstances << " draws=" << stats.drawCalls
                      << " CPU_ms=" << stats.cpuMilliseconds << " GPU_ms=" << stats.gpuMilliseconds
                      << '\n';
        if (!m_Capture.empty()) {
            auto rgba = m_Renderer->ReadPixels();
            std::ostringstream path;
            path << m_Capture << "/frame-" << std::setw(4) << std::setfill('0') << m_Frame
                 << ".ppm";
            std::ofstream out(path.str(), std::ios::binary);
            out << "P6\n640 360\n255\n";
            for (int y = 359; y >= 0; --y)
                for (int x = 0; x < 640; ++x)
                    out.write(reinterpret_cast<const char *>(
                                  rgba.data() + static_cast<std::size_t>((y * 640 + x) * 4)),
                              3);
            if (!out)
                throw std::runtime_error("capture failed");
        }
    }
    void Shutdown() override {
        m_CrowdAnimators.clear();
        m_Machine.reset();
        m_World->Shutdown();
        m_Audio->Shutdown();
        m_Assets->Shutdown();
        m_Model.reset();
        m_Box.reset();
        m_Renderer.reset();
        m_Scene.Clear();
        std::cout << "shutdown bodies=" << m_World->GetBodyCount()
                  << " characters=" << m_World->GetCharacterCount()
                  << " constraints=" << m_World->GetConstraintCount()
                  << " voices=" << m_Audio->GetLiveVoiceCount()
                  << " assets=" << m_Assets->GetLiveAssetCount()
                  << " GPU=" << Render::RenderDevice::GetLiveResourceCount() << '\n';
    }

  private:
    void AddBox(Vec3 position, Vec3 half, Physics3D::Motion motion = Physics3D::Motion::Static,
                Quaternion rotation = {}) {
        Physics3D::BodyDesc b;
        b.pose = {position, rotation};
        b.shape.halfExtents = half;
        b.motion = motion;
        const auto id = m_World->AddBody(b);
        const auto entity = m_Scene.CreateEntity();
        m_Scene.Add(entity, Scene::Transform3D{position, rotation, half * 2});
        m_Bindings.push_back({id, entity});
        m_BoxEntities.push_back(entity);
    }
    int m_Frames, m_Frame = 0;
    std::string m_Capture;
    bool m_Crowd, m_NullAudio, m_RootMotion, m_Jump = false, m_Debug = false;
    Vec3 m_Input;
    std::unique_ptr<Physics3D::World> m_World;
    Physics3D::CharacterId m_Character = 0;
    Scene::Scene m_Scene;
    Scene::Entity m_CharacterEntity;
    std::vector<Scene::Entity> m_BoxEntities;
    std::vector<Physics3D::TransformBinding> m_Bindings;
    Render3D::ModelData m_Data;
    std::unique_ptr<Render3D::Model> m_Model, m_Box;
    std::unique_ptr<Render3D::Renderer3D> m_Renderer;
    Render3D::Camera3D m_Camera;
    Render3D::RenderSettings m_Settings;
    std::unique_ptr<Animation::SkeletalStateMachine> m_Machine;
    Animation::Pose m_PreviousPose, m_CurrentPose;
    std::vector<std::unique_ptr<Animation::Animator>> m_CrowdAnimators;
    std::unique_ptr<Assets::AssetManager> m_Assets;
    std::unique_ptr<Audio::AudioSystem> m_Audio;
    Assets::AssetHandle<Assets::AudioAsset> m_Tone;
    Audio::VoiceId m_Voice = 0;
};
} // namespace
int main(int argc, char **argv) {
    try {
        int frames = 0;
        std::string capture;
        bool crowd = false, nullAudio = false, root = false;
        for (int i = 1; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--frames" && i + 1 < argc)
                frames = std::stoi(argv[++i]);
            else if (a == "--capture" && i + 1 < argc)
                capture = argv[++i];
            else if (a == "--crowd")
                crowd = true;
            else if (a == "--null-audio")
                nullAudio = true;
            else if (a == "--root-motion")
                root = true;
            else
                throw std::invalid_argument("PhysicsAnimation3D [--frames N] [--capture DIR] "
                                            "[--crowd] [--null-audio] [--root-motion]");
        }
        Demo demo(frames, capture, crowd, nullAudio, root);
        demo.Run();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
