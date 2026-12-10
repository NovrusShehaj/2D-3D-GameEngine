// SpriteBatch.cpp
// P08: CPU-side sprite commands, texture/layer sorting, and one dynamic draw
// call per contiguous texture/layer/blend group.
#include "Engine/Render2D/SpriteBatch.hpp"

#include "Engine/Core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace Engine::Render2D {
namespace {
constexpr float kTexelInset = 1.0f / 64.0f;
}
namespace {

const char *kVertexShader = "#version 330 core\n"
                            "layout(location = 0) in vec2 aPosition;\n"
                            "layout(location = 1) in vec2 aUV;\n"
                            "layout(location = 2) in vec4 aColor;\n"
                            "out vec2 vUV;\n"
                            "out vec4 vColor;\n"
                            "uniform mat4 uProjection;\n"
                            "void main() { vUV = aUV; vColor = aColor; "
                            "gl_Position = uProjection * vec4(aPosition, 0.0, 1.0); }\n";

const char *kFragmentShader = "#version 330 core\n"
                              "in vec2 vUV;\n"
                              "in vec4 vColor;\n"
                              "uniform sampler2D uTexture;\n"
                              "out vec4 FragColor;\n"
                              "void main() { FragColor = texture(uTexture, vUV) * vColor; }\n";

struct SpriteVertex {
    float x;
    float y;
    float u;
    float v;
    float r;
    float g;
    float b;
    float a;
};

bool SameGroup(const SpriteDraw &left, const SpriteDraw &right) noexcept {
    return left.layer == right.layer && left.blend == right.blend && left.texture == right.texture;
}

} // namespace

SpriteBatch::SpriteBatch() noexcept = default;

SpriteBatch::~SpriteBatch() { Destroy(); }

bool SpriteBatch::Create(Render::RenderDevice &device, std::size_t capacity) {
    Destroy();
    if (!device.IsValid() || capacity == 0 ||
        capacity > std::numeric_limits<std::size_t>::max() / (sizeof(SpriteVertex) * 4u)) {
        Log::Error("[render2d] sprite batch create rejected");
        return false;
    }

    m_Device = &device;
    m_Capacity = capacity;
    m_Layout = Render::VertexLayout({{0, 2, 0}, {1, 2, 8}, {2, 4, 16}}, 32);
    if (!m_Layout.IsValid()) {
        Destroy();
        return false;
    }
    if (!m_Shader.Create(kVertexShader, kFragmentShader)) {
        Log::Error("[render2d] sprite batch shader failed: ", m_Shader.GetError());
        Destroy();
        return false;
    }

    std::vector<SpriteVertex> vertices(m_Capacity * 4u);
    std::vector<std::uint32_t> indices(m_Capacity * 6u);
    for (std::size_t i = 0; i < m_Capacity; ++i) {
        const std::uint32_t base = static_cast<std::uint32_t>(i * 4u);
        const std::size_t offset = i * 6u;
        indices[offset + 0] = base + 0;
        indices[offset + 1] = base + 1;
        indices[offset + 2] = base + 2;
        indices[offset + 3] = base + 0;
        indices[offset + 4] = base + 2;
        indices[offset + 5] = base + 3;
    }
    if (!m_VertexBuffer.Create(vertices.data(), vertices.size() * sizeof(SpriteVertex),
                               Render::BufferUsage::Dynamic) ||
        !m_IndexBuffer.Create(indices.data(), static_cast<std::uint32_t>(indices.size()),
                              Render::BufferUsage::Dynamic)) {
        Log::Error("[render2d] sprite batch buffer creation failed");
        Destroy();
        return false;
    }
    return true;
}

void SpriteBatch::Destroy() noexcept {
    m_Active = false;
    m_Commands.clear();
    m_IndexBuffer.Destroy();
    m_VertexBuffer.Destroy();
    m_Shader.Destroy();
    m_Device = nullptr;
    m_Capacity = 0;
    m_LastDrawCalls = 0;
    m_LastSpriteCount = 0;
}

bool SpriteBatch::IsValid() const noexcept {
    return m_Device != nullptr && m_Device->IsValid() && m_Shader.IsValid() &&
           m_VertexBuffer.IsValid() && m_IndexBuffer.IsValid() && m_Capacity > 0;
}

void SpriteBatch::Begin(const Camera2D &camera, Render::BlendMode defaultBlend) {
    if (!IsValid()) {
        return;
    }
    m_Active = true;
    m_Commands.clear();
    m_LastDrawCalls = 0;
    m_LastSpriteCount = 0;
    m_Camera = camera;
    m_DefaultBlend = defaultBlend;

    const Viewport viewport = m_Camera.ComputeViewport();
    m_Device->SetViewport(viewport.x, viewport.y, viewport.width, viewport.height);
    m_Device->SetDepthTest(false);
    m_Device->SetDepthWrite(false);
    m_Device->SetBlendMode(m_DefaultBlend);
    m_Device->SetUniformMat4(m_Shader, "uProjection", m_Camera.GetProjection());
    m_Device->SetUniformInt(m_Shader, "uTexture", 0);
}

void SpriteBatch::Draw(const SpriteDraw &sprite) {
    if (!m_Active || sprite.texture == nullptr || !sprite.texture->IsValid() ||
        sprite.destination.width <= 0.0f || sprite.destination.height <= 0.0f) {
        return;
    }
    m_Commands.push_back(sprite);
}

void SpriteBatch::Draw(const Render::Texture2D &texture, Rect source, Rect destination,
                       Render::Color tint, float rotation, Vec2 origin, bool flipX, bool flipY,
                       int layer, int order, Render::BlendMode blend) {
    SpriteDraw sprite;
    sprite.texture = &texture;
    sprite.source = source;
    sprite.destination = destination;
    sprite.origin = origin;
    sprite.rotation = rotation;
    sprite.tint = tint;
    sprite.flipX = flipX;
    sprite.flipY = flipY;
    sprite.layer = layer;
    sprite.order = order;
    sprite.blend = blend;
    Draw(sprite);
}

void SpriteBatch::End() {
    if (!m_Active) {
        return;
    }
    m_Active = false;
    if (!IsValid() || m_Commands.empty()) {
        return;
    }

    if (m_Commands.size() > m_Capacity) {
        std::size_t capacity = m_Capacity;
        while (capacity < m_Commands.size() &&
               capacity <= std::numeric_limits<std::size_t>::max() / 2u) {
            capacity *= 2u;
        }
        m_VertexBuffer.Destroy();
        m_IndexBuffer.Destroy();
        std::vector<SpriteVertex> vertices(capacity * 4u);
        std::vector<std::uint32_t> indices(capacity * 6u);
        for (std::size_t i = 0; i < capacity; ++i) {
            const std::uint32_t base = static_cast<std::uint32_t>(i * 4u);
            const std::size_t offset = i * 6u;
            indices[offset + 0] = base + 0;
            indices[offset + 1] = base + 1;
            indices[offset + 2] = base + 2;
            indices[offset + 3] = base + 0;
            indices[offset + 4] = base + 2;
            indices[offset + 5] = base + 3;
        }
        if (!m_VertexBuffer.Create(vertices.data(), vertices.size() * sizeof(SpriteVertex),
                                   Render::BufferUsage::Dynamic) ||
            !m_IndexBuffer.Create(indices.data(), static_cast<std::uint32_t>(indices.size()),
                                  Render::BufferUsage::Dynamic)) {
            Log::Error("[render2d] sprite batch resize failed");
            return;
        }
        m_Capacity = capacity;
    }

    std::vector<const SpriteDraw *> sorted;
    sorted.reserve(m_Commands.size());
    for (const SpriteDraw &command : m_Commands) {
        sorted.push_back(&command);
    }
    std::stable_sort(
        sorted.begin(), sorted.end(), [](const SpriteDraw *left, const SpriteDraw *right) {
            if (left->layer != right->layer) {
                return left->layer < right->layer;
            }
            if (left->blend != right->blend) {
                return static_cast<int>(left->blend) < static_cast<int>(right->blend);
            }
            if (left->texture != right->texture) {
                return std::less<const Render::Texture2D *>{}(left->texture, right->texture);
            }
            return left->order < right->order;
        });

    std::vector<const SpriteDraw *> group;
    group.reserve(m_Capacity);
    for (const SpriteDraw *command : sorted) {
        if (!group.empty() &&
            (!SameGroup(*group.front(), *command) || group.size() >= m_Capacity)) {
            Flush(group);
            group.clear();
        }
        group.push_back(command);
    }
    if (!group.empty()) {
        Flush(group);
    }
}

void SpriteBatch::Flush(const std::vector<const SpriteDraw *> &group) {
    if (group.empty() || !IsValid()) {
        return;
    }

    std::vector<SpriteVertex> vertices;
    std::vector<std::uint32_t> indices;
    vertices.reserve(group.size() * 4u);
    indices.reserve(group.size() * 6u);

    for (const SpriteDraw *sprite : group) {
        const Render::Texture2D &texture = *sprite->texture;
        const float textureWidth = static_cast<float>(texture.GetWidth());
        const float textureHeight = static_cast<float>(texture.GetHeight());
        if (textureWidth <= 0.0f || textureHeight <= 0.0f) {
            continue;
        }

        // P13: for nearest-filtered textures, inset by 1/64 texel so GPU
        // interpolation error at a region's outer fragments never samples the
        // neighbouring atlas cell. Interior samples are unchanged below 32x
        // magnification. Linear-filtered textures are not inset (a 1:1 blit
        // stays exact).
        const bool inset = texture.GetFilter() == Render::TextureFilter::Nearest;
        const float insetU =
            inset && sprite->source.width > 0.0f ? kTexelInset / textureWidth : 0.0f;
        const float insetV =
            inset && sprite->source.height > 0.0f ? kTexelInset / textureHeight : 0.0f;
        float u0 = sprite->source.x / textureWidth + insetU;
        float u1 = (sprite->source.x + sprite->source.width) / textureWidth - insetU;
        float v0 = 1.0f - (sprite->source.y + sprite->source.height) / textureHeight + insetV;
        float v1 = 1.0f - sprite->source.y / textureHeight - insetV;
        if (sprite->flipX) {
            std::swap(u0, u1);
        }
        if (sprite->flipY) {
            std::swap(v0, v1);
        }

        const float local[4][2] = {{0.0f, 0.0f},
                                   {sprite->destination.width, 0.0f},
                                   {sprite->destination.width, sprite->destination.height},
                                   {0.0f, sprite->destination.height}};
        const float cosine = std::cos(sprite->rotation);
        const float sine = std::sin(sprite->rotation);
        const Render::Color tint = sprite->tint;
        const std::uint32_t base = static_cast<std::uint32_t>(vertices.size());
        for (int i = 0; i < 4; ++i) {
            const float lx = local[i][0] - sprite->origin.x;
            const float ly = local[i][1] - sprite->origin.y;
            const float wx = lx * cosine - ly * sine + sprite->destination.x;
            const float wy = lx * sine + ly * cosine + sprite->destination.y;
            const float u = i == 0 || i == 3 ? u0 : u1;
            const float v = i < 2 ? v1 : v0;
            vertices.push_back({wx, wy, u, v, tint.r, tint.g, tint.b, tint.a});
        }
        indices.push_back(base + 0);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
        indices.push_back(base + 0);
        indices.push_back(base + 2);
        indices.push_back(base + 3);
    }

    if (vertices.empty() || indices.size() > std::numeric_limits<std::uint32_t>::max()) {
        return;
    }
    if (!m_VertexBuffer.Update(vertices.data(), vertices.size() * sizeof(SpriteVertex)) ||
        !m_IndexBuffer.Update(indices.data(), static_cast<std::uint32_t>(indices.size()))) {
        return;
    }

    m_Device->SetBlendMode(group.front()->blend);
    m_Device->BindTexture(*group.front()->texture, 0);
    m_Device->Draw(m_VertexBuffer, m_Layout, m_Shader, Render::PrimitiveType::Triangles,
                   static_cast<std::uint32_t>(indices.size()), &m_IndexBuffer);
    ++m_LastDrawCalls;
    m_LastSpriteCount += group.size();
}

} // namespace Engine::Render2D
