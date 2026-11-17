// DevTools.cpp
// P19: Dear ImGui developer tools driven by engine input and drawn through the
// engine RenderDevice. Compiled only into the optional DevUI target.
#include "Engine/DevUI/DevTools.hpp"

#include "Engine/Assets/HotReload.hpp"
#include "Engine/Core/LogHistory.hpp"
#include "Engine/Core/Profiler.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Math/Mat4.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"
#include "Engine/Scene/Scene.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

namespace Engine::DevUI {
namespace {

constexpr std::size_t kFrameHistory = 240;
constexpr float kRadiansToDegrees = 57.2957795f;

const char *const kVertexShader = R"(#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
uniform mat4 uProjection;
out vec2 vUV;
out vec4 vColor;
void main() {
    vUV = aUV;
    vColor = aColor;
    gl_Position = uProjection * vec4(aPosition, 0.0, 1.0);
}
)";

const char *const kFragmentShader = R"(#version 330 core
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uTexture;
out vec4 FragColor;
void main() { FragColor = vColor * texture(uTexture, vUV); }
)";

struct GpuVertex {
    float x, y, u, v, r, g, b, a;
};

struct KeyMapping {
    Key key;
    ImGuiKey imgui;
};

const KeyMapping kKeys[] = {
    {Key::Tab, ImGuiKey_Tab},
    {Key::Left, ImGuiKey_LeftArrow},
    {Key::Right, ImGuiKey_RightArrow},
    {Key::Up, ImGuiKey_UpArrow},
    {Key::Down, ImGuiKey_DownArrow},
    {Key::PageUp, ImGuiKey_PageUp},
    {Key::PageDown, ImGuiKey_PageDown},
    {Key::Home, ImGuiKey_Home},
    {Key::End, ImGuiKey_End},
    {Key::Insert, ImGuiKey_Insert},
    {Key::Delete, ImGuiKey_Delete},
    {Key::Backspace, ImGuiKey_Backspace},
    {Key::Space, ImGuiKey_Space},
    {Key::Enter, ImGuiKey_Enter},
    {Key::Escape, ImGuiKey_Escape},
    {Key::KpEnter, ImGuiKey_KeypadEnter},
    {Key::Apostrophe, ImGuiKey_Apostrophe},
    {Key::Comma, ImGuiKey_Comma},
    {Key::Minus, ImGuiKey_Minus},
    {Key::Period, ImGuiKey_Period},
    {Key::Slash, ImGuiKey_Slash},
    {Key::Semicolon, ImGuiKey_Semicolon},
    {Key::Equal, ImGuiKey_Equal},
    {Key::LeftBracket, ImGuiKey_LeftBracket},
    {Key::Backslash, ImGuiKey_Backslash},
    {Key::RightBracket, ImGuiKey_RightBracket},
    {Key::GraveAccent, ImGuiKey_GraveAccent},
    {Key::LeftShift, ImGuiKey_LeftShift},
    {Key::RightShift, ImGuiKey_RightShift},
    {Key::LeftControl, ImGuiKey_LeftCtrl},
    {Key::RightControl, ImGuiKey_RightCtrl},
    {Key::LeftAlt, ImGuiKey_LeftAlt},
    {Key::RightAlt, ImGuiKey_RightAlt},
    {Key::LeftSuper, ImGuiKey_LeftSuper},
    {Key::RightSuper, ImGuiKey_RightSuper},
};

// Rotation order R = Ry(yaw) * Rx(pitch) * Rz(roll); angles in radians.
Quaternion Multiply(Quaternion a, Quaternion b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Quaternion FromEuler(float pitch, float yaw, float roll) {
    const Quaternion qx{std::sin(pitch * 0.5f), 0.0f, 0.0f, std::cos(pitch * 0.5f)};
    const Quaternion qy{0.0f, std::sin(yaw * 0.5f), 0.0f, std::cos(yaw * 0.5f)};
    const Quaternion qz{0.0f, 0.0f, std::sin(roll * 0.5f), std::cos(roll * 0.5f)};
    return Multiply(Multiply(qy, qx), qz);
}

void ToEuler(Quaternion q, float &pitch, float &yaw, float &roll) {
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (length > 1e-8f) {
        q = {q.x / length, q.y / length, q.z / length, q.w / length};
    }
    const float m02 = 2.0f * (q.x * q.z + q.w * q.y);
    const float m10 = 2.0f * (q.x * q.y + q.w * q.z);
    const float m11 = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
    const float m12 = 2.0f * (q.y * q.z - q.w * q.x);
    const float m22 = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
    pitch = std::asin(std::clamp(-m12, -1.0f, 1.0f));
    yaw = std::atan2(m02, m22);
    roll = std::atan2(m10, m11);
}

ImVec4 LevelColor(Log::Level level) {
    switch (level) {
    case Log::Level::Trace:
    case Log::Level::Debug:
        return {0.6f, 0.6f, 0.65f, 1.0f};
    case Log::Level::Info:
        return {0.85f, 0.88f, 0.92f, 1.0f};
    case Log::Level::Warning:
        return {1.0f, 0.8f, 0.3f, 1.0f};
    case Log::Level::Error:
    case Log::Level::Fatal:
        return {1.0f, 0.4f, 0.35f, 1.0f};
    }
    return {1, 1, 1, 1};
}

std::string EntityLabel(const Scene::Scene &scene, Scene::Entity entity) {
    std::string label;
    if (const Scene::Tag *tag = scene.Get<Scene::Tag>(entity)) {
        label = tag->name;
    }
    if (label.empty()) {
        label = "entity";
    }
    return label + " #" + std::to_string(entity.index);
}

} // namespace

struct DevTools::Impl {
    Window *window = nullptr;
    Render::RenderDevice *device = nullptr;
    ImGuiContext *context = nullptr;
    Render::Texture2D font;
    Render::Shader shader;
    Render::VertexBuffer vertices;
    Render::IndexBuffer indices;
    Render::VertexLayout layout{{{0, 2, 0}, {1, 2, 8}, {2, 4, 16}}, sizeof(GpuVertex)};
    std::vector<GpuVertex> staging;
    std::array<float, kFrameHistory> frames{};
    std::size_t frameCount = 0;
    std::size_t frameNext = 0;
    std::array<bool, sizeof(kKeys) / sizeof(kKeys[0])> keyDown{};
    std::array<bool, 3> mouseDown{};
    bool ownsTextInput = false;
    std::uint64_t framesBegun = 0;
    std::map<std::string, Scene::Entity> selection;
    std::map<std::string, std::string> saveStatus;
    std::array<bool, 6> showLevels{false, true, true, true, true, true};
    ImGuiTextFilter logFilter;

    void Activate() const { ImGui::SetCurrentContext(context); }
};

DevTools::DevTools(Window &window, Render::RenderDevice *device)
    : m_Impl(std::make_unique<Impl>()) {
    Impl &impl = *m_Impl;
    impl.window = &window;
    impl.device = device;
    IMGUI_CHECKVERSION();
    impl.context = ImGui::CreateContext();
    impl.Activate();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; // never write imgui.ini into the working directory
    io.LogFilename = nullptr;
    io.BackendPlatformName = "GameEngine InputSystem";
    io.BackendRendererName = "GameEngine RenderDevice";
    // No keyboard navigation: the overlay takes the keyboard only while a
    // widget is active (text field, drag), so gameplay keys keep working.
    ImGui::StyleColorsDark();
    ImGui::GetStyle().WindowRounding = 4.0f;

    unsigned char *pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    if (device != nullptr) {
        Render::TextureDesc desc;
        desc.width = width;
        desc.height = height;
        desc.format = Render::TextureFormat::RGBA8;
        desc.filter = Render::TextureFilter::Linear;
        desc.wrap = Render::TextureWrap::ClampToEdge;
        desc.pixels = pixels;
        if (!impl.font.Create(desc) || !impl.shader.Create(kVertexShader, kFragmentShader)) {
            const std::string error = impl.shader.GetError();
            ImGui::DestroyContext(impl.context);
            throw std::runtime_error("DevTools GPU resources failed: " + error);
        }
        io.Fonts->SetTexID(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(&impl.font)));
    }
}

DevTools::~DevTools() {
    if (m_Impl && m_Impl->context != nullptr) {
        ImGui::DestroyContext(m_Impl->context);
        m_Impl->context = nullptr;
    }
}

std::size_t DevTools::GetFrameHistorySize() const noexcept { return m_Impl->frameCount; }

// Valid any time after the first visible BeginFrame: ImGui keeps the capture
// flags computed by the latest NewFrame until the next one.
bool DevTools::WantsKeyboard() const noexcept {
    if (!m_Visible || m_Impl->framesBegun == 0) {
        return false;
    }
    m_Impl->Activate();
    return ImGui::GetIO().WantCaptureKeyboard;
}

bool DevTools::WantsMouse() const noexcept {
    if (!m_Visible || m_Impl->framesBegun == 0) {
        return false;
    }
    m_Impl->Activate();
    return ImGui::GetIO().WantCaptureMouse;
}

void DevTools::BeginFrame(InputSystem &input, float deltaSeconds) {
    Impl &impl = *m_Impl;
    Keyboard &keyboard = input.GetKeyboard();
    if (keyboard.IsKeyJustPressed(m_ToggleKey)) {
        m_Visible = !m_Visible;
    }
    const float delta = std::isfinite(deltaSeconds) && deltaSeconds > 0.0f ? deltaSeconds : 1e-4f;
    impl.frames[impl.frameNext] = delta * 1000.0f;
    impl.frameNext = (impl.frameNext + 1) % kFrameHistory;
    impl.frameCount = std::min(impl.frameCount + 1, kFrameHistory);

    impl.Activate();
    if (!m_Visible) {
        if (impl.ownsTextInput) {
            keyboard.StopTextInput();
            impl.ownsTextInput = false;
        }
        m_FrameActive = false;
        return;
    }
    ImGuiIO &io = ImGui::GetIO();
    const float width = static_cast<float>(impl.window->GetWidth());
    const float height = static_cast<float>(impl.window->GetHeight());
    io.DisplaySize = ImVec2(std::max(1.0f, width), std::max(1.0f, height));
    const float framebufferWidth = static_cast<float>(impl.window->GetFramebufferWidth());
    const float framebufferHeight = static_cast<float>(impl.window->GetFramebufferHeight());
    io.DisplayFramebufferScale = ImVec2(width > 0.0f ? framebufferWidth / width : 1.0f,
                                        height > 0.0f ? framebufferHeight / height : 1.0f);
    io.DeltaTime = delta;

    const Mouse &mouse = input.GetMouse();
    const Vec2 position = mouse.GetPosition();
    io.AddMousePosEvent(position.x, position.y);
    const MouseButton buttons[3] = {MouseButton::Left, MouseButton::Right, MouseButton::Middle};
    for (int i = 0; i < 3; ++i) {
        const bool down =
            mouse.IsButtonPressed(buttons[i]) || mouse.IsButtonJustPressed(buttons[i]);
        if (down != impl.mouseDown[static_cast<std::size_t>(i)]) {
            io.AddMouseButtonEvent(i, down);
            impl.mouseDown[static_cast<std::size_t>(i)] = down;
        }
    }
    const Vec2 scroll = mouse.GetScrollDelta();
    if (scroll.x != 0.0f || scroll.y != 0.0f) {
        io.AddMouseWheelEvent(scroll.x, scroll.y);
    }

    for (std::size_t i = 0; i < impl.keyDown.size(); ++i) {
        const bool down = keyboard.IsKeyPressed(kKeys[i].key);
        const bool tapped = keyboard.IsKeyJustPressed(kKeys[i].key) && !down;
        if (tapped) {
            io.AddKeyEvent(kKeys[i].imgui, true);
            io.AddKeyEvent(kKeys[i].imgui, false);
        } else if (down != impl.keyDown[i]) {
            io.AddKeyEvent(kKeys[i].imgui, down);
        }
        impl.keyDown[i] = down;
    }
    for (int letter = 0; letter < 26; ++letter) {
        const Key key = static_cast<Key>(static_cast<int>(Key::A) + letter);
        io.AddKeyEvent(static_cast<ImGuiKey>(ImGuiKey_A + letter), keyboard.IsKeyPressed(key));
    }
    for (int digit = 0; digit < 10; ++digit) {
        const Key key = static_cast<Key>(static_cast<int>(Key::Num0) + digit);
        io.AddKeyEvent(static_cast<ImGuiKey>(ImGuiKey_0 + digit), keyboard.IsKeyPressed(key));
    }
    io.AddKeyEvent(ImGuiMod_Ctrl, keyboard.IsKeyPressed(Key::LeftControl) ||
                                      keyboard.IsKeyPressed(Key::RightControl));
    io.AddKeyEvent(ImGuiMod_Shift,
                   keyboard.IsKeyPressed(Key::LeftShift) || keyboard.IsKeyPressed(Key::RightShift));
    io.AddKeyEvent(ImGuiMod_Alt,
                   keyboard.IsKeyPressed(Key::LeftAlt) || keyboard.IsKeyPressed(Key::RightAlt));

    const std::vector<char> &text = keyboard.GetTextInput();
    if (!text.empty()) {
        std::string utf8(text.begin(), text.end());
        io.AddInputCharactersUTF8(utf8.c_str());
    }
    if (io.WantTextInput && !keyboard.IsTextInputEnabled()) {
        keyboard.StartTextInput();
        impl.ownsTextInput = true;
    } else if (!io.WantTextInput && impl.ownsTextInput) {
        keyboard.StopTextInput();
        impl.ownsTextInput = false;
    }

    ImGui::NewFrame();
    ++impl.framesBegun;
    m_FrameActive = true;
}

void DevTools::ShowPerformance(const FrameReport &report) {
    if (!m_FrameActive) {
        return;
    }
    Impl &impl = *m_Impl;
    impl.Activate();
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(360, 440), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Performance")) {
        ImGui::End();
        return;
    }
    std::array<float, kFrameHistory> ordered{};
    float total = 0.0f;
    float worst = 0.0f;
    for (std::size_t i = 0; i < impl.frameCount; ++i) {
        const std::size_t index =
            (impl.frameNext + kFrameHistory - impl.frameCount + i) % kFrameHistory;
        ordered[i] = impl.frames[index];
        total += ordered[i];
        worst = std::max(worst, ordered[i]);
    }
    const float average = impl.frameCount > 0 ? total / static_cast<float>(impl.frameCount) : 0.0f;
    char overlay[64];
    std::snprintf(overlay, sizeof(overlay), "%.2f ms avg, %.2f ms max",
                  static_cast<double>(average), static_cast<double>(worst));
    ImGui::PlotLines("##frames", ordered.data(), static_cast<int>(impl.frameCount), 0, overlay,
                     0.0f, std::max(33.4f, worst * 1.1f), ImVec2(-1, 70));
    ImGui::Text("%.1f FPS (last %zu frames)",
                average > 0.0f ? static_cast<double>(1000.0f / average) : 0.0, impl.frameCount);

    if (ImGui::CollapsingHeader("CPU scopes", ImGuiTreeNodeFlags_DefaultOpen)) {
        const Profiler::FrameProfile &profile = Profiler::GetLastFrame();
        ImGui::Text("frame %llu: %.3f ms", static_cast<unsigned long long>(profile.frameIndex),
                    profile.frameMilliseconds);
        if (ImGui::BeginTable("scopes", 3,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("scope");
            ImGui::TableSetupColumn("ms");
            ImGui::TableSetupColumn("calls");
            ImGui::TableHeadersRow();
            for (std::size_t i = 0; i < profile.count; ++i) {
                const Profiler::ScopeStats &scope = profile.scopes[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Indent(static_cast<float>(scope.depth) * 10.0f + 0.01f);
                ImGui::TextUnformatted(scope.name);
                ImGui::Unindent(static_cast<float>(scope.depth) * 10.0f + 0.01f);
                ImGui::TableNextColumn();
                ImGui::Text("%.3f", scope.milliseconds);
                ImGui::TableNextColumn();
                ImGui::Text("%u", scope.calls);
            }
            ImGui::EndTable();
        }
    }
    if (ImGui::CollapsingHeader("GPU and draw calls", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (report.gpuAvailable) {
            ImGui::Text("GPU frame: %.3f ms", report.gpuMilliseconds);
        } else {
            ImGui::TextUnformatted("GPU frame: n/a (no timer, or results pending)");
        }
        if (report.has3D) {
            if (report.gpu3DAvailable) {
                ImGui::Text("3D GPU passes: %.3f ms", report.gpu3DMilliseconds);
            } else {
                ImGui::TextUnformatted("3D GPU passes: pending (timer queries lag a few frames)");
            }
            ImGui::Text("3D CPU submit: %.3f ms", report.cpuRender3DMilliseconds);
            ImGui::Text("3D draws %llu, shadow draws %llu, triangles %llu",
                        static_cast<unsigned long long>(report.drawCalls3D),
                        static_cast<unsigned long long>(report.shadowDrawCalls3D),
                        static_cast<unsigned long long>(report.triangles3D));
            ImGui::Text("visible %llu, culled %llu",
                        static_cast<unsigned long long>(report.visible3D),
                        static_cast<unsigned long long>(report.culled3D));
        }
        ImGui::Text("2D draw calls: %llu", static_cast<unsigned long long>(report.drawCalls2D));
        ImGui::Text("DevTools draw calls: %llu", static_cast<unsigned long long>(m_LastDrawCalls));
    }
    if (ImGui::CollapsingHeader("Memory and resources", ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto budget = [](const char *label, const Allocator *allocator) {
            if (allocator == nullptr) {
                ImGui::Text("%s: not initialized", label);
                return;
            }
            const double size = static_cast<double>(allocator->GetSize());
            const float fraction =
                size > 0.0 ? static_cast<float>(static_cast<double>(allocator->GetUsed()) / size)
                           : 0.0f;
            char text[96];
            std::snprintf(text, sizeof(text), "%s %zu / %zu KiB (peak %zu)", label,
                          allocator->GetUsed() / 1024, allocator->GetSize() / 1024,
                          allocator->GetPeak() / 1024);
            ImGui::ProgressBar(fraction, ImVec2(-1, 0), text);
        };
        budget("frame arena", Memory::GetLinearAllocator());
        budget("pool", Memory::GetPoolAllocator());
        ImGui::Text("GPU objects %llu, native backings %zu",
                    static_cast<unsigned long long>(Render::RenderDevice::GetLiveResourceCount()),
                    Memory::GetLiveBackingCount());
        ImGui::Text("assets %llu, voices %llu, entities %llu",
                    static_cast<unsigned long long>(report.liveAssets),
                    static_cast<unsigned long long>(report.liveVoices),
                    static_cast<unsigned long long>(report.entities));
        ImGui::Text("2D bodies %llu, 3D bodies %llu",
                    static_cast<unsigned long long>(report.bodies2D),
                    static_cast<unsigned long long>(report.bodies3D));
    }
    ImGui::End();
}

void DevTools::ShowLog(const Log::History &history) {
    if (!m_FrameActive) {
        return;
    }
    Impl &impl = *m_Impl;
    impl.Activate();
    ImGui::SetNextWindowPos(ImVec2(10, 460), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(560, 220), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Log")) {
        ImGui::End();
        return;
    }
    const char *names[] = {"trace", "debug", "info", "warning", "error", "fatal"};
    for (std::size_t i = 1; i < impl.showLevels.size(); ++i) {
        if (i > 1) {
            ImGui::SameLine();
        }
        bool show = impl.showLevels[i];
        char label[48];
        std::snprintf(
            label, sizeof(label), "%s (%llu)", names[i],
            static_cast<unsigned long long>(history.GetCount(static_cast<Log::Level>(i))));
        if (ImGui::Checkbox(label, &show)) {
            impl.showLevels[i] = show;
        }
    }
    impl.logFilter.Draw("filter", 200.0f);
    ImGui::Separator();
    ImGui::BeginChild("lines", ImVec2(0, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar);
    const std::vector<Log::History::Entry> entries = history.Snapshot();
    std::vector<const Log::History::Entry *> visible;
    visible.reserve(entries.size());
    for (const auto &entry : entries) {
        const auto level = static_cast<std::size_t>(entry.level);
        if (level < impl.showLevels.size() && impl.showLevels[level] &&
            impl.logFilter.PassFilter(entry.text.c_str())) {
            visible.push_back(&entry);
        }
    }
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(visible.size()));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const auto *entry = visible[static_cast<std::size_t>(row)];
            ImGui::PushStyleColor(ImGuiCol_Text, LevelColor(entry->level));
            ImGui::Text("[%s] %s", Log::ToString(entry->level), entry->text.c_str());
            ImGui::PopStyleColor();
        }
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::End();
}

bool DevTools::ShowSceneInspector(Scene::Scene &scene, const std::string &title,
                                  const std::function<bool(std::string &error)> &save) {
    if (!m_FrameActive) {
        return false;
    }
    Impl &impl = *m_Impl;
    impl.Activate();
    bool edited = false;
    ImGui::SetNextWindowPos(ImVec2(380, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(520, 420), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(title.c_str())) {
        ImGui::End();
        return false;
    }
    Scene::Entity &selected = impl.selection[title];
    if (!scene.IsAlive(selected)) {
        selected = {};
    }
    ImGui::Text("%zu entities", scene.GetEntityCount());
    ImGui::SameLine();
    if (ImGui::SmallButton("+ 2D")) {
        selected = scene.CreateEntity();
        scene.Add(selected, Scene::Tag{"new 2D entity"});
        scene.Add(selected, Scene::Transform2D{});
        edited = true;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+ 3D")) {
        selected = scene.CreateEntity();
        scene.Add(selected, Scene::Tag{"new 3D entity"});
        scene.Add(selected, Scene::Transform3D{});
        edited = true;
    }
    if (save) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Save")) {
            std::string error;
            impl.saveStatus[title] = save(error) ? "saved" : "save failed: " + error;
        }
        const auto status = impl.saveStatus.find(title);
        if (status != impl.saveStatus.end()) {
            ImGui::SameLine();
            ImGui::TextUnformatted(status->second.c_str());
        }
    }
    ImGui::Separator();
    ImGui::BeginChild("entities", ImVec2(180, 0), ImGuiChildFlags_Borders);
    for (const Scene::Entity entity : scene.GetEntities()) {
        const std::string label = EntityLabel(scene, entity);
        ImGui::PushID(static_cast<int>(entity.index));
        if (ImGui::Selectable(label.c_str(), entity == selected)) {
            selected = entity;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("components");
    if (scene.IsAlive(selected)) {
        ImGui::PushID(static_cast<int>(selected.index));
        if (Scene::Tag *tag = scene.Get<Scene::Tag>(selected)) {
            char buffer[128];
            std::snprintf(buffer, sizeof(buffer), "%s", tag->name.c_str());
            if (ImGui::InputText("tag", buffer, sizeof(buffer))) {
                tag->name = buffer;
                edited = true;
            }
        }
        if (Scene::Transform2D *transform = scene.Get<Scene::Transform2D>(selected)) {
            ImGui::SeparatorText("Transform2D");
            edited |= ImGui::DragFloat2("position##2d", &transform->position.x, 0.5f);
            edited |= ImGui::DragFloat2("scale##2d", &transform->scale.x, 0.01f);
            float degrees = transform->rotation * kRadiansToDegrees;
            if (ImGui::DragFloat("rotation##2d", &degrees, 0.5f)) {
                transform->rotation = degrees / kRadiansToDegrees;
                edited = true;
            }
        }
        if (Scene::Transform3D *transform = scene.Get<Scene::Transform3D>(selected)) {
            ImGui::SeparatorText("Transform3D");
            edited |= ImGui::DragFloat3("position##3d", &transform->position.x, 0.05f);
            float pitch = 0.0f;
            float yaw = 0.0f;
            float roll = 0.0f;
            ToEuler(transform->rotation, pitch, yaw, roll);
            float euler[3] = {pitch * kRadiansToDegrees, yaw * kRadiansToDegrees,
                              roll * kRadiansToDegrees};
            if (ImGui::DragFloat3("pitch/yaw/roll", euler, 0.5f)) {
                transform->rotation =
                    FromEuler(euler[0] / kRadiansToDegrees, euler[1] / kRadiansToDegrees,
                              euler[2] / kRadiansToDegrees);
                edited = true;
            }
            edited |= ImGui::DragFloat3("scale##3d", &transform->scale.x, 0.01f, 0.001f, 1000.0f);
        }
        if (Scene::Sprite *sprite = scene.Get<Scene::Sprite>(selected)) {
            ImGui::SeparatorText("Sprite");
            ImGui::Text("texture: %s", sprite->texture.c_str());
            edited |= ImGui::DragFloat4("source", &sprite->source.x, 1.0f);
            edited |= ImGui::ColorEdit4("tint", &sprite->tint.r);
            edited |= ImGui::DragInt("layer", &sprite->layer);
            edited |= ImGui::Checkbox("flip x", &sprite->flipX);
        }
        if (Scene::Camera *camera = scene.Get<Scene::Camera>(selected)) {
            ImGui::SeparatorText("Camera");
            edited |= ImGui::DragFloat2("position##camera", &camera->position.x, 0.5f);
            edited |= ImGui::DragFloat("zoom", &camera->zoom, 0.01f, 0.01f, 100.0f);
            edited |= ImGui::Checkbox("primary", &camera->primary);
        }
        if (const Scene::TilemapRef *map = scene.Get<Scene::TilemapRef>(selected)) {
            ImGui::SeparatorText("TilemapRef");
            ImGui::Text("map: %s", map->map.c_str());
        }
        if (const Scene::Hierarchy *hierarchy = scene.Get<Scene::Hierarchy>(selected)) {
            ImGui::SeparatorText("Hierarchy");
            ImGui::Text("parent: %s", hierarchy->parent.IsValid()
                                          ? EntityLabel(scene, hierarchy->parent).c_str()
                                          : "(root)");
        }
        ImGui::Separator();
        if (ImGui::Button("Destroy entity")) {
            scene.DestroyEntity(selected);
            selected = {};
            edited = true;
        }
        ImGui::PopID();
    } else {
        ImGui::TextUnformatted("Select an entity.");
    }
    ImGui::EndChild();
    ImGui::End();
    return edited;
}

void DevTools::ShowHotReload(const Assets::HotReloader &reloader) {
    if (!m_FrameActive) {
        return;
    }
    m_Impl->Activate();
    ImGui::SetNextWindowPos(ImVec2(580, 460), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(320, 180), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Hot reload")) {
        ImGui::End();
        return;
    }
    ImGui::Text("watching %zu assets", reloader.GetWatchCount());
    ImGui::Text("reloads %llu, failures %llu",
                static_cast<unsigned long long>(reloader.GetReloadCount()),
                static_cast<unsigned long long>(reloader.GetFailureCount()));
    ImGui::Separator();
    const auto &events = reloader.GetRecentEvents();
    for (auto it = events.rbegin(); it != events.rend(); ++it) {
        if (it->success) {
            ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.5f, 1), "reloaded %s", it->path.c_str());
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.4f, 1), "%s: %s", it->path.c_str(),
                               it->error.c_str());
        }
    }
    ImGui::End();
}

void DevTools::ShowDebugToggles(DebugToggles &toggles) {
    if (!m_FrameActive) {
        return;
    }
    m_Impl->Activate();
    ImGui::SetNextWindowPos(ImVec2(910, 10), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }
    ImGui::Checkbox("2D colliders", &toggles.colliders2D);
    ImGui::Checkbox("3D colliders", &toggles.colliders3D);
    ImGui::Checkbox("pause simulation", &toggles.pauseSimulation);
    if (toggles.pauseSimulation) {
        ImGui::SameLine();
        if (ImGui::Button("step")) {
            toggles.stepOnce = true;
        }
    }
    ImGui::TextUnformatted("F1 hides these tools");
    ImGui::End();
}

void DevTools::EndFrame(int framebufferWidth, int framebufferHeight) {
    if (!m_FrameActive) {
        return;
    }
    Impl &impl = *m_Impl;
    impl.Activate();
    m_FrameActive = false;
    ImGui::Render();
    ImDrawData *data = ImGui::GetDrawData();
    m_LastDrawCalls = 0;
    if (impl.device == nullptr || data == nullptr || framebufferWidth <= 0 ||
        framebufferHeight <= 0) {
        return;
    }
    Render::RenderDevice &device = *impl.device;
    device.SetViewport(0, 0, framebufferWidth, framebufferHeight);
    device.SetDepthTest(false);
    device.SetBlend(true);
    device.SetBlendMode(Render::BlendMode::Alpha);
    const ImVec2 origin = data->DisplayPos;
    const ImVec2 size = data->DisplaySize;
    const ImVec2 scale = data->FramebufferScale;
    const Mat4 projection =
        Mat4::Orthographic(origin.x, origin.x + size.x, origin.y + size.y, origin.y);
    device.SetUniformMat4(impl.shader, "uProjection", projection);
    device.SetUniformInt(impl.shader, "uTexture", 0);

    for (int listIndex = 0; listIndex < data->CmdListsCount; ++listIndex) {
        const ImDrawList *list = data->CmdLists[listIndex];
        impl.staging.resize(static_cast<std::size_t>(list->VtxBuffer.Size));
        for (int i = 0; i < list->VtxBuffer.Size; ++i) {
            const ImDrawVert &source = list->VtxBuffer[i];
            const ImU32 color = source.col;
            impl.staging[static_cast<std::size_t>(i)] = {
                source.pos.x,
                source.pos.y,
                source.uv.x,
                source.uv.y,
                static_cast<float>((color >> IM_COL32_R_SHIFT) & 0xFFu) / 255.0f,
                static_cast<float>((color >> IM_COL32_G_SHIFT) & 0xFFu) / 255.0f,
                static_cast<float>((color >> IM_COL32_B_SHIFT) & 0xFFu) / 255.0f,
                static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFFu) / 255.0f};
        }
        const std::size_t bytes = impl.staging.size() * sizeof(GpuVertex);
        if (bytes == 0) {
            continue;
        }
        if (!impl.vertices.IsValid() || impl.vertices.GetSize() < bytes) {
            // Grow geometrically; Create() requires initial data.
            const std::vector<unsigned char> zeros(bytes * 2, 0);
            if (!impl.vertices.Create(zeros.data(), zeros.size(), Render::BufferUsage::Dynamic)) {
                return;
            }
        }
        impl.vertices.Update(impl.staging.data(), bytes);
        for (int commandIndex = 0; commandIndex < list->CmdBuffer.Size; ++commandIndex) {
            const ImDrawCmd &command = list->CmdBuffer[commandIndex];
            if (command.UserCallback != nullptr || command.ElemCount == 0) {
                continue;
            }
            const float clipX0 = (command.ClipRect.x - origin.x) * scale.x;
            const float clipY0 = (command.ClipRect.y - origin.y) * scale.y;
            const float clipX1 = (command.ClipRect.z - origin.x) * scale.x;
            const float clipY1 = (command.ClipRect.w - origin.y) * scale.y;
            if (clipX1 <= clipX0 || clipY1 <= clipY0) {
                continue;
            }
            const auto count = static_cast<std::uint32_t>(command.ElemCount);
            static_assert(sizeof(ImDrawIdx) == sizeof(std::uint32_t),
                          "DevUI expects 32-bit ImDrawIdx");
            const auto *source =
                reinterpret_cast<const std::uint32_t *>(list->IdxBuffer.Data + command.IdxOffset);
            if (!impl.indices.IsValid() || impl.indices.GetCount() < count) {
                const std::vector<std::uint32_t> zeros(static_cast<std::size_t>(count) * 2, 0u);
                if (!impl.indices.Create(zeros.data(), count * 2, Render::BufferUsage::Dynamic)) {
                    return;
                }
            }
            impl.indices.Update(source, count);
            device.SetScissor(true, static_cast<int>(clipX0),
                              framebufferHeight - static_cast<int>(clipY1),
                              static_cast<int>(clipX1 - clipX0), static_cast<int>(clipY1 - clipY0));
            const auto *texture = reinterpret_cast<const Render::Texture2D *>(
                static_cast<std::uintptr_t>(command.GetTexID()));
            if (texture != nullptr) {
                device.BindTexture(*texture, 0);
            }
            device.Draw(impl.vertices, impl.layout, impl.shader, Render::PrimitiveType::Triangles,
                        count, &impl.indices);
            ++m_LastDrawCalls;
        }
    }
    device.SetScissor(false, 0, 0, 0, 0);
    ++m_RenderedFrames;
}

} // namespace Engine::DevUI
