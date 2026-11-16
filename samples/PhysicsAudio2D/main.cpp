#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Audio/AudioSystem.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Gameplay/CharacterController.hpp"
#include "Engine/Render2D/Camera2D.hpp"
#include "Engine/Render2D/DebugDraw.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/TextRenderer.hpp"
#include "Engine/Render2D/Tilemap.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
using namespace Engine;
namespace {
Config Configuration() {
    Config c;
    c.title = "Physics + Audio: arrows / space / down";
    c.width = 640;
    c.height = 360;
    c.frameLimiter = true;
    c.frameLimitRate = 60;
    return c;
}
class Demo final : public Application {
  public:
    Demo(bool nullAudio, int frames, std::string capture)
        : Application(Configuration()), m_NullAudio(nullAudio), m_Frames(frames),
          m_Capture(std::move(capture)) {}
    void Initialize() override {
        m_Device = std::make_unique<Render::RenderDevice>(GetWindow());
        if (!m_Batch.Create(*m_Device) || !m_Draw.Create() || !m_Text.Create())
            throw std::runtime_error("demo graphics initialization");
        m_Camera.SetVirtualResolution(640, 360);
        m_Camera.SetPosition({320, 180});
        Render2D::Tilemap map;
        map.width = 20;
        map.height = 1;
        map.tileWidth = 32;
        map.tileHeight = 32;
        map.tilesetColumns = 1;
        map.tilesetRows = 1;
        map.tiles.assign(20, 1);
        m_World.AddTileGrid(map, {0, 320});
        m_World.Add({{200, 240, 100, 8}, {}, false, true});
        m_Platform = m_World.Add({{350, 270, 100, 8}, {}, false, true});
        m_World.Add({{520, 250, 20, 70}, {}, true});
        m_Player = m_World.Add({{50, 290, 18, 30}});
        m_Controller = std::make_unique<Gameplay::CharacterController>(m_Player);
        m_Assets = std::make_unique<Assets::AssetManager>(nullptr, "tests/assets/audio");
        m_Audio = std::make_unique<Audio::AudioSystem>(m_NullAudio);
        m_Tone = m_Assets->Load<Assets::AudioAsset>("tone.wav");
        m_Audio->SetVolume(Audio::Bus::Master, 0.3f);
        if (!m_Capture.empty())
            std::filesystem::create_directories(m_Capture);
    }
    void FixedUpdate(float dt) override {
        auto &keys = GetInputSystem().GetKeyboard();
        Gameplay::CharacterInput input;
        if (m_Frames > 0) {
            input.horizontal = m_Tick < 160 ? 1.0f : -1.0f;
            input.jumpPressed = m_Tick == 35 || m_Tick == 100 || m_Tick == 170;
            input.jumpHeld = m_Tick % 65 < 45;
        } else {
            input.horizontal = (keys.IsKeyPressed(Key::Right) ? 1.0f : 0.0f) -
                               (keys.IsKeyPressed(Key::Left) ? 1.0f : 0.0f);
            input.jumpPressed = m_Jump;
            input.jumpHeld = keys.IsKeyPressed(Key::Space);
            input.dropThrough = keys.IsKeyPressed(Key::Down);
        }
        m_Jump = false;
        m_World.BeginStep();
        m_World.Move(m_Platform, {m_Tick % 120 < 60 ? 0.5f : -0.5f, 0}, false, m_Player);
        m_Controller->Step(m_World, input, dt);
        m_World.EndStep();
        if (input.jumpPressed)
            m_Audio->Play(*m_Assets->Get(m_Tone));
        if (m_NullAudio)
            m_Audio->Mix(800);
        m_Audio->CollectFinished();
        ++m_Tick;
    }
    void Update(float) override {
        auto &keys = GetInputSystem().GetKeyboard();
        m_Jump = m_Jump || keys.IsKeyJustPressed(Key::Space);
        if (keys.IsKeyJustPressed(Key::Escape))
            Close();
        if (m_Frames > 0 && ++m_RenderFrame >= m_Frames)
            Close();
    }
    void OnWindowEvent(const WindowEvent &e) override {
        if (m_Audio &&
            (e.type == WindowEventType::FocusLost || e.type == WindowEventType::FocusGained))
            m_Audio->SetFocused(e.type == WindowEventType::FocusGained);
    }
    void Render() override {
        m_Camera.SetWindowSize(static_cast<int>(GetFramebufferWidth()),
                               static_cast<int>(GetFramebufferHeight()));
        m_Device->Clear({0.04f, 0.06f, 0.1f, 1});
        m_Batch.Begin(m_Camera);
        m_World.Draw(m_Draw, m_Batch);
        m_Draw.Rectangle(m_Batch, m_World.Get(m_Player)->bounds, {0.3f, 0.7f, 1, 1}, 1, true);
        m_Draw.Text(m_Batch, m_Text, "ARROWS MOVE / SPACE JUMP / DOWN DROP", {20, 20});
        m_Draw.Text(m_Batch, m_Text, m_Controller->IsGrounded() ? "GROUNDED" : "AIRBORNE",
                    {20, 40});
        m_Batch.End();
        if (!m_Capture.empty()) {
            std::vector<unsigned char> pixels;
            const int width = static_cast<int>(GetFramebufferWidth()),
                      height = static_cast<int>(GetFramebufferHeight());
            if (!m_Device->ReadPixels(0, 0, width, height, pixels))
                throw std::runtime_error("capture failed");
            std::ostringstream name;
            name << m_Capture << "/frame-" << std::setw(4) << std::setfill('0') << m_RenderFrame
                 << ".ppm";
            std::ofstream out(name.str(), std::ios::binary);
            out << "P6\n" << width << ' ' << height << "\n255\n";
            for (int y = height - 1; y >= 0; --y)
                for (int x = 0; x < width; ++x) {
                    const auto i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                    static_cast<std::size_t>(x)) *
                                   4;
                    out.write(reinterpret_cast<const char *>(pixels.data() + i), 3);
                }
            if (!out)
                throw std::runtime_error("capture write failed");
        }
    }
    void Shutdown() override {
        m_Audio.reset();
        m_Assets.reset();
        m_Text.Destroy();
        m_Draw.Destroy();
        m_Batch.Destroy();
        m_Device.reset();
    }

  private:
    bool m_NullAudio, m_Jump = false;
    int m_Frames, m_RenderFrame = 0, m_Tick = 0;
    std::string m_Capture;
    Physics2D::World m_World;
    Physics2D::BodyId m_Player = 0, m_Platform = 0;
    std::unique_ptr<Gameplay::CharacterController> m_Controller;
    std::unique_ptr<Assets::AssetManager> m_Assets;
    Assets::AssetHandle<Assets::AudioAsset> m_Tone;
    std::unique_ptr<Audio::AudioSystem> m_Audio;
    std::unique_ptr<Render::RenderDevice> m_Device;
    Render2D::Camera2D m_Camera;
    Render2D::SpriteBatch m_Batch;
    Render2D::DebugDraw m_Draw;
    Render2D::TextRenderer m_Text;
};
} // namespace
int main(int argc, char **argv) {
    try {
        bool nullAudio = false;
        int frames = 0;
        std::string capture;
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            if (a == "--null-audio")
                nullAudio = true;
            else if (a == "--frames" && i + 1 < argc)
                frames = std::stoi(argv[++i]);
            else if (a == "--capture" && i + 1 < argc)
                capture = argv[++i];
            else
                throw std::invalid_argument(
                    "PhysicsAudio2D [--null-audio] [--frames N] [--capture DIR]");
        }
        Demo demo(nullAudio, frames, capture);
        demo.Run();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
