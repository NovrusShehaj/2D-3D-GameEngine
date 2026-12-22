// TutorialPlatformer: the finished program from docs/tutorial-platformer.md.
// Each "snippet" region below is quoted verbatim by the tutorial; the
// tutorial-snippets CTest fails if the document and this file drift apart.
// snippet-begin: includes
#include "Engine/Core/Application.hpp"
#include "Engine/Gameplay/CameraFollow.hpp"
#include "Engine/Gameplay/CharacterController.hpp"
#include "Engine/Input/ActionMap.hpp"
#include "Engine/Physics2D/World.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render2D/Camera2D.hpp"
#include "Engine/Render2D/DebugDraw.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/Tilemap.hpp"

#include <iostream>
#include <memory>
#include <string>
// snippet-end

using namespace Engine;

namespace {

// snippet-begin: actions
enum : ActionId { Move, Jump, Quit };

void BindDefaults(ActionMap &actions) {
    actions.AddAction("move", ActionType::Axis);
    actions.AddAction("jump", ActionType::Button);
    actions.AddAction("quit", ActionType::Button);
    actions.SetBindings(Move, {InputBinding::FromKey(Key::Left, -1.0f),
                               InputBinding::FromKey(Key::Right, 1.0f),
                               InputBinding::FromGamepadAxis(GamepadAxis::LeftX)});
    actions.SetBindings(Jump, {InputBinding::FromKey(Key::Space),
                               InputBinding::FromGamepadButton(GamepadButton::A)});
    actions.SetBindings(Quit, {InputBinding::FromKey(Key::Escape)});
}
// snippet-end

class MiniPlatformer final : public Application {
  public:
    explicit MiniPlatformer(int frames)
        : Application(MakeConfig(frames > 0)), m_FrameLimit(frames) {
        BindDefaults(m_Actions);
    }

    // snippet-begin: level
    void Initialize() override {
        m_Device = std::make_unique<Render::RenderDevice>(GetWindow());
        if (!m_Batch.Create(*m_Device) || !m_Draw.Create()) {
            throw std::runtime_error("renderer initialization failed");
        }
        m_Camera.SetVirtualResolution(320.0f, 180.0f);

        // A 60x12 tile level: a floor with one gap and a few steps.
        Render2D::Tilemap map;
        map.width = 60;
        map.height = 12;
        map.tileWidth = 16;
        map.tileHeight = 16;
        map.tilesetColumns = 1;
        map.tilesetRows = 1;
        map.tiles.assign(static_cast<std::size_t>(map.width * map.height), 0);
        for (int x = 0; x < map.width; ++x) {
            if (x < 20 || x > 23) {
                map.SetTile(x, 11, 1); // floor, with a gap at 20-23
            }
        }
        for (int step = 0; step < 3; ++step) {
            for (int y = 10 - step; y <= 10; ++y) {
                map.SetTile(30 + step, y, 1); // a three-step staircase
            }
        }
        m_World.AddTileGrid(map);
        m_Goal = m_World.Add({{56.0f * 16.0f, 8.0f * 16.0f, 16.0f, 48.0f}, {}, true});
        m_Player = m_World.Add({{32.0f, 150.0f, 10.0f, 14.0f}});
        m_Controller = std::make_unique<Gameplay::CharacterController>(m_Player);

        Gameplay::CameraFollowSettings follow;
        follow.bounds = {0.0f, 0.0f, 60.0f * 16.0f, 12.0f * 16.0f};
        follow.clampToBounds = true;
        m_Follow.SetSettings(follow);
        m_Follow.Snap({37.0f, 164.0f}, {320.0f, 180.0f});
    }
    // snippet-end

    // snippet-begin: input
    void ProcessInput(float) override { m_Latch.Push(m_Actions.Update(GetInputSystem())); }
    // snippet-end

    // snippet-begin: simulation
    void FixedUpdate(float dt) override {
        const ActionFrame input = m_Latch.Consume();
        if (input.WasPressed(Quit)) {
            Close();
        }
        Gameplay::CharacterInput command;
        command.horizontal = input.GetValue(Move);
        command.jumpPressed = input.WasPressed(Jump);
        command.jumpHeld = input.IsDown(Jump);

        m_World.BeginStep();
        m_Controller->Step(m_World, command, dt);
        m_World.EndStep();

        for (const Physics2D::TriggerEvent &event : m_World.GetTriggerEvents()) {
            if (event.entered && (event.first == m_Goal || event.second == m_Goal)) {
                std::cout << "Goal reached!\n";
                Close();
            }
        }
        const Rect body = m_World.Get(m_Player)->bounds;
        if (body.y > 12.0f * 16.0f + 64.0f) { // fell into the gap: start again
            m_World.Remove(m_Player);
            m_Player = m_World.Add({{32.0f, 150.0f, 10.0f, 14.0f}});
            m_Controller = std::make_unique<Gameplay::CharacterController>(m_Player);
        }
        m_Follow.Update({body.x + 5.0f, body.Bottom()}, {320.0f, 180.0f}, dt);
    }
    // snippet-end

    void Update(float) override {
        if (m_FrameLimit > 0 && ++m_Frames >= m_FrameLimit) {
            Close();
        }
    }

    // snippet-begin: render
    void Render() override {
        m_Camera.SetWindowSize(static_cast<int>(GetFramebufferWidth()),
                               static_cast<int>(GetFramebufferHeight()));
        m_Follow.Apply(m_Camera);
        m_Device->Clear({0.35f, 0.6f, 0.85f, 1.0f});
        m_Batch.Begin(m_Camera);
        m_World.Draw(m_Draw, m_Batch); // collider debug view
        m_Draw.Rectangle(m_Batch, m_World.Get(m_Player)->bounds, {1.0f, 0.8f, 0.3f, 1.0f}, 1.0f,
                         true);
        m_Batch.End();
    }
    // snippet-end

    // snippet-begin: shutdown
    void Shutdown() override {
        m_Draw.Destroy();
        m_Batch.Destroy();
        m_Device.reset(); // GPU objects first, while the window still exists
    }
    // snippet-end

  private:
    static Config MakeConfig(bool smokeTest) {
        Config config;
        config.title = "Tutorial platformer";
        config.width = 960;
        config.height = 540;
        // Smoke runs must not wait on vsync: a hidden window can be throttled.
        config.vsync = !smokeTest;
        return config;
    }

    int m_FrameLimit = 0;
    int m_Frames = 0;
    ActionMap m_Actions;
    ActionLatch m_Latch;
    std::unique_ptr<Render::RenderDevice> m_Device;
    Render2D::SpriteBatch m_Batch;
    Render2D::DebugDraw m_Draw;
    Render2D::Camera2D m_Camera;
    Physics2D::World m_World;
    Physics2D::BodyId m_Player = 0;
    Physics2D::BodyId m_Goal = 0;
    std::unique_ptr<Gameplay::CharacterController> m_Controller;
    Gameplay::CameraFollow m_Follow;
};

} // namespace

// snippet-begin: main
int main(int argc, char **argv) {
    try {
        const int frames = argc == 3 && std::string(argv[1]) == "--frames" ? std::stoi(argv[2]) : 0;
        MiniPlatformer game(frames);
        game.Run();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "TutorialPlatformer: " << error.what() << '\n';
        return 1;
    }
}
// snippet-end
