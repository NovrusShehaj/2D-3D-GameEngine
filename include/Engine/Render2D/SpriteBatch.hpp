// SpriteBatch.hpp
//
// P08: sortable textured sprite batch. Commands are drawn by layer, then order,
// then submission order. Adjacent commands sharing layer, blend mode, and
// texture use the same draw call.
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"
#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"
#include "Engine/Render2D/Camera2D.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Engine::Render2D {

struct SpriteDraw {
    const Render::Texture2D *texture = nullptr;
    Rect source;      // pixels, top-left origin
    Rect destination; // world coordinates, top-left origin
    Vec2 origin;      // rotation origin in destination-local pixels
    float rotation = 0.0f;
    Render::Color tint;
    bool flipX = false;
    bool flipY = false;
    int layer = 0;
    int order = 0;
    // Omitted means inherit the current Begin() mode; explicit Alpha is an override.
    std::optional<Render::BlendMode> blend;
};

class SpriteBatch {
  public:
    SpriteBatch() noexcept;
    ~SpriteBatch();

    SpriteBatch(const SpriteBatch &) = delete;
    SpriteBatch &operator=(const SpriteBatch &) = delete;

    bool Create(Render::RenderDevice &device, std::size_t capacity = 4096);
    void Destroy() noexcept;
    bool IsValid() const noexcept;

    void Begin(const Camera2D &camera, Render::BlendMode defaultBlend = Render::BlendMode::Alpha);
    void Draw(const SpriteDraw &sprite);

    void Draw(const Render::Texture2D &texture, Rect source, Rect destination,
              Render::Color tint = Render::Color(1.0f, 1.0f, 1.0f, 1.0f), float rotation = 0.0f,
              Vec2 origin = {}, bool flipX = false, bool flipY = false, int layer = 0,
              int order = 0, std::optional<Render::BlendMode> blend = std::nullopt);

    void End();

    std::uint64_t GetLastDrawCallCount() const noexcept { return m_LastDrawCalls; }
    std::uint64_t GetLastSpriteCount() const noexcept { return m_LastSpriteCount; }
    std::size_t GetCapacity() const noexcept { return m_Capacity; }

  private:
    void Flush(const std::vector<const SpriteDraw *> &group);
    bool Resize(std::size_t capacity);

    Render::RenderDevice *m_Device = nullptr;
    Render::Shader m_Shader;
    Render::VertexBuffer m_VertexBuffer;
    Render::IndexBuffer m_IndexBuffer;
    Render::VertexLayout m_Layout;

    Camera2D m_Camera;
    Render::BlendMode m_DefaultBlend = Render::BlendMode::Alpha;
    std::vector<SpriteDraw> m_Commands;
    std::size_t m_Capacity = 0;
    std::uint64_t m_LastDrawCalls = 0;
    std::uint64_t m_LastSpriteCount = 0;
    bool m_Active = false;
};

} // namespace Engine::Render2D
