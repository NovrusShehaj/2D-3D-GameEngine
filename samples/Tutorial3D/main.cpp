// Tutorial3D: the finished program from docs/tutorial-3d.md.
// Each "snippet" region below is quoted verbatim by the tutorial; the
// tutorial-snippets CTest fails if the document and this file drift apart.
// snippet-begin: includes
#include "Engine/Animation/SkeletalAnimation.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Input/ActionMap.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Render3D/Renderer3D.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <string>
// snippet-end

using namespace Engine;

namespace {

// snippet-begin: actions
enum : ActionId { MoveX, MoveY, Jump, Quit };

void BindDefaults(ActionMap &actions) {
    actions.AddAction("move_x", ActionType::Axis);
    actions.AddAction("move_y", ActionType::Axis);
    actions.AddAction("jump", ActionType::Button);
    actions.AddAction("quit", ActionType::Button);
    actions.SetBindings(MoveX,
                        {InputBinding::FromKey(Key::A, -1.0f), InputBinding::FromKey(Key::D, 1.0f),
                         InputBinding::FromGamepadAxis(GamepadAxis::LeftX)});
    actions.SetBindings(MoveY,
                        {InputBinding::FromKey(Key::W, 1.0f), InputBinding::FromKey(Key::S, -1.0f),
                         InputBinding::FromGamepadAxis(GamepadAxis::LeftY, -1.0f)});
    actions.SetBindings(Jump, {InputBinding::FromKey(Key::Space),
                               InputBinding::FromGamepadButton(GamepadButton::A)});
    actions.SetBindings(Quit, {InputBinding::FromKey(Key::Escape)});
}
// snippet-end

// snippet-begin: box
// A unit cube with one material; Transform scale gives each box its size.
Render3D::ModelData Box(Render::Color color, Vec3 emissive = {}) {
    Render3D::ModelData data;
    Render3D::MeshData mesh;
    const Vec3 normals[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const Vec3 n : normals) {
        // Two in-plane axes for this face, ordered so the winding faces outward.
        const Vec3 u = std::fabs(n.y) > 0.5f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 v = Cross(n, u);
        const auto start = static_cast<std::uint32_t>(mesh.vertices.size());
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const auto &[a, b] : corners) {
            Render3D::Vertex vertex;
            vertex.position = n * 0.5f + u * (0.5f * a) + v * (0.5f * b);
            vertex.normal = n;
            mesh.vertices.push_back(vertex);
        }
        mesh.indices.insert(mesh.indices.end(),
                            {start, start + 1, start + 2, start, start + 2, start + 3});
    }
    data.meshes.push_back(mesh);
    Render3D::Material material;
    material.baseColor = color;
    material.emissive = emissive;
    material.metallic = 0.0f;
    material.roughness = 0.7f;
    data.materials.push_back(material);
    return data;
}
// snippet-end

class Tutorial final : public Application {
  public:
    explicit Tutorial(int frames) : Application(MakeConfig(frames)), m_Frames(frames) {}

  private:
    static Config MakeConfig(int frames) {
        Config config;
        config.title = "Tutorial3D | WASD move, Space jump, Esc quit";
        config.width = 1280;
        config.height = 720;
        config.vsync = frames == 0; // smoke runs must not wait for a hidden window's vsync
        return config;
    }

    // snippet-begin: initialize
    void Initialize() override {
        BindDefaults(m_Actions);
        m_Assets = std::make_unique<Assets::AssetManager>(nullptr, TUTORIAL3D_ASSET_ROOT);
        std::string error;
        if (!Render3D::GltfLoader::Load(*m_Assets, "scene3d/models/humanoid.gltf", m_Character,
                                        error)) {
            throw std::runtime_error(error);
        }
        m_Hero = std::make_unique<Render3D::Model>(m_Character);
        m_Stone = std::make_unique<Render3D::Model>(Box({0.55f, 0.53f, 0.50f, 1}));
        m_Wood = std::make_unique<Render3D::Model>(Box({0.58f, 0.38f, 0.20f, 1}));
        m_Lamp = std::make_unique<Render3D::Model>(Box({1, 0.8f, 0.4f, 1}, {6, 4, 1.5f}));
        m_Renderer = std::make_unique<Render3D::Renderer3D>(1280, 720);

        // Physics: a static floor, a dynamic crate and the player's capsule.
        Physics3D::BodyDesc floor;
        floor.shape.halfExtents = {10, 0.5f, 10};
        floor.pose.position = {0, -0.5f, 0};
        m_World.AddBody(floor);
        Physics3D::BodyDesc crate;
        crate.shape.halfExtents = {0.5f, 0.5f, 0.5f};
        crate.pose.position = {2, 0.5f, -2};
        crate.motion = Physics3D::Motion::Dynamic;
        crate.mass = 6;
        m_Crate = m_World.AddBody(crate);
        m_Player = m_World.AddCharacter({{0, 0.9f, 3}, {}});

        // Animation: idle <-> walk driven by the "speed" parameter.
        using Transition = Animation::AnimationTransition;
        m_Animation = std::make_unique<Animation::SkeletalStateMachine>(
            m_Character.rig, m_Character.clips,
            std::vector<Animation::AnimationState>{{"idle", 0}, {"walk", 1}},
            std::vector<Transition>{
                {"idle", "walk", "speed", Transition::Comparison::Greater, 0.2f},
                {"walk", "idle", "speed", Transition::Comparison::Less, 0.2f}},
            "idle");

        m_Audio = std::make_unique<Audio::AudioSystem>(true); // null mixer: no device needed
        m_Chime = m_Assets->Load<Assets::AudioAsset>("scene3d/audio/chime.wav");
    }
    // snippet-end

    void ProcessInput(float) override { m_Latch.Push(m_Actions.Update(GetInputSystem())); }

    // snippet-begin: simulate
    void FixedUpdate(float dt) override {
        const ActionFrame input = m_Latch.Consume();
        if (input.WasPressed(Quit)) {
            Close();
        }
        // Camera looks toward -Z, so "forward" (W) is -Z and "right" (D) is +X.
        const Vec3 velocity = Vec3{input.GetValue(MoveX), 0, -input.GetValue(MoveY)} * 3.5f;
        m_World.SetCharacterInput(m_Player, velocity, input.WasPressed(Jump));
        m_World.Step();
        m_Speed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        if (m_Speed > 0.1f) {
            m_Yaw = std::atan2(velocity.x, velocity.z);
        }
        m_Animation->SetParameter("speed", m_Speed);
        m_Animation->Update(dt);

        // A trigger: standing within 1.2 m of the lamp post lights it once.
        const Vec3 feet = m_World.GetCharacterPose(m_Player).position - Vec3{0, 0.9f, 0};
        const Vec3 toLamp = feet - kLampPost;
        if (!m_Lit && toLamp.x * toLamp.x + toLamp.z * toLamp.z < 1.2f * 1.2f) {
            m_Lit = true;
            m_Audio->PlaySpatial(*m_Assets->Get(m_Chime), {kLampPost, 1, 30});
            std::cout << "lamp lit\n";
        }
        m_Audio->Mix(800); // the null mixer advances only when asked
        m_Audio->CollectFinished();
    }
    // snippet-end

    void Update(float) override {
        if (m_Frames > 0 && ++m_Frame >= m_Frames) {
            Close();
        }
    }

    // snippet-begin: render
    void Render() override {
        const float alpha = GetInterpolationAlpha();
        const int width = static_cast<int>(GetFramebufferWidth());
        const int height = static_cast<int>(GetFramebufferHeight());
        if (width <= 0 || height <= 0) {
            return;
        }
        if (m_Renderer->GetWidth() != width || m_Renderer->GetHeight() != height) {
            m_Renderer->Resize(width, height);
        }
        const Vec3 feet = m_World.GetCharacterPose(m_Player, alpha).position - Vec3{0, 0.9f, 0};
        m_Camera.aspect = static_cast<float>(width) / static_cast<float>(height);
        m_Camera.target = feet + Vec3{0, 1.2f, 0};
        m_Camera.position = feet + Vec3{0, 3.5f, 6.0f}; // follow from behind and above

        std::vector<Render3D::Instance> items;
        const auto add = [&items](const Render3D::Model &model, Mat4 transform,
                                  const Animation::Pose *pose = nullptr) {
            const auto draws = model.Instances(transform, pose);
            items.insert(items.end(), draws.begin(), draws.end());
        };
        add(*m_Stone, TRS({0, -0.5f, 0}, {}, {20, 1, 20}));
        const Physics3D::Pose crate = m_World.Interpolate(m_Crate, alpha);
        add(*m_Wood, TRS(crate.position, crate.rotation));
        add(*m_Stone, TRS(kLampPost + Vec3{0, 0.6f, 0}, {}, {0.3f, 1.2f, 0.3f}));
        if (m_Lit) {
            add(*m_Lamp, TRS(kLampPost + Vec3{0, 1.4f, 0}, {}, {0.4f, 0.4f, 0.4f}));
        }
        const Quaternion facing{0, std::sin(m_Yaw / 2), 0, std::cos(m_Yaw / 2)};
        add(*m_Hero, TRS(feet, facing), &m_Animation->GetAnimator().GetPose());

        Render3D::Lighting lighting;
        lighting.sun.direction = {-0.5f, -1.0f, -0.4f};
        if (m_Lit) {
            lighting.points.push_back({kLampPost + Vec3{0, 1.6f, 0}, {1, 0.75f, 0.4f}, 12, 8});
        }
        m_Renderer->Render(m_Camera, items, lighting);
        m_Renderer->Present(width, height);
    }
    // snippet-end

    // snippet-begin: shutdown
    void Shutdown() override {
        m_Audio->Shutdown();
        m_Assets->Shutdown();
        m_World.Shutdown();
        m_Hero.reset();
        m_Stone.reset();
        m_Wood.reset();
        m_Lamp.reset();
        m_Renderer.reset(); // GPU objects go first, while the window still exists
    }
    // snippet-end

    static constexpr Vec3 kLampPost{-3, 0, -1};
    int m_Frames = 0;
    int m_Frame = 0;
    ActionMap m_Actions;
    ActionLatch m_Latch;
    std::unique_ptr<Assets::AssetManager> m_Assets;
    Render3D::ModelData m_Character;
    std::unique_ptr<Render3D::Model> m_Hero, m_Stone, m_Wood, m_Lamp;
    std::unique_ptr<Render3D::Renderer3D> m_Renderer;
    Render3D::Camera3D m_Camera;
    Physics3D::World m_World;
    Physics3D::BodyId m_Crate = 0;
    Physics3D::CharacterId m_Player = 0;
    std::unique_ptr<Animation::SkeletalStateMachine> m_Animation;
    std::unique_ptr<Audio::AudioSystem> m_Audio;
    Assets::AssetHandle<Assets::AudioAsset> m_Chime;
    float m_Speed = 0;
    float m_Yaw = 0;
    bool m_Lit = false;
};

} // namespace

// snippet-begin: main
int main(int argc, char **argv) {
    try {
        const int frames = argc == 3 && std::string(argv[1]) == "--frames" ? std::stoi(argv[2]) : 0;
        Tutorial tutorial(frames);
        tutorial.Run();
        return 0;
    } catch (const std::exception &exception) {
        std::cerr << "fatal: " << exception.what() << '\n';
        return 1;
    }
}
// snippet-end
