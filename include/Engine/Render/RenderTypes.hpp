// RenderTypes.hpp
//
// P06: engine-owned render types. No OpenGL header or GL name is exposed by
// the public render API.
#pragma once

#include <cstdint>
#include <initializer_list>
#include <vector>

namespace Engine::Render {

struct Color {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 1.0f;

    constexpr Color() noexcept = default;
    constexpr Color(float red, float green, float blue, float alpha = 1.0f) noexcept
        : r(red), g(green), b(blue), a(alpha) {}
};

enum class PrimitiveType : std::uint32_t { Triangles, Lines };
enum class BufferUsage : std::uint32_t { Static, Dynamic };
enum class TextureFormat : std::uint32_t { RGBA8, RGB8, R8 };
enum class TextureFilter : std::uint32_t { Nearest, Linear };
enum class TextureWrap : std::uint32_t { Repeat, ClampToEdge };
enum class BlendMode : std::uint32_t { None, Alpha, Additive };

// Float vertex attribute. Components is 1-4; offset and stride are bytes.
struct VertexAttribute {
    std::uint32_t location = 0;
    std::uint32_t components = 0;
    std::uint32_t offset = 0;
};

class VertexLayout {
  public:
    VertexLayout() noexcept = default;
    VertexLayout(std::initializer_list<VertexAttribute> attributes, std::uint32_t stride);

    const std::vector<VertexAttribute> &GetAttributes() const noexcept { return m_Attributes; }
    std::uint32_t GetStride() const noexcept { return m_Stride; }
    bool IsValid() const noexcept { return m_Valid; }

  private:
    std::vector<VertexAttribute> m_Attributes;
    std::uint32_t m_Stride = 0;
    bool m_Valid = false;
};

struct TextureDesc {
    int width = 0;
    int height = 0;
    TextureFormat format = TextureFormat::RGBA8;
    TextureFilter filter = TextureFilter::Nearest;
    TextureWrap wrap = TextureWrap::ClampToEdge;
    const void *pixels = nullptr; // Tightly packed rows; may be null when allocating.
};

} // namespace Engine::Render
