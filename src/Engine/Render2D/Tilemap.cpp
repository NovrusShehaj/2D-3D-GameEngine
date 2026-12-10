// Tilemap.cpp
// P08: static chunked tile geometry, one draw call per non-empty chunk.
#include "Engine/Render2D/Tilemap.hpp"

#include "Engine/Core/Log.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace Engine::Render2D {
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

struct TileVertex {
    float x;
    float y;
    float u;
    float v;
    float r;
    float g;
    float b;
    float a;
};

} // namespace

bool Tilemap::IsValid() const noexcept {
    return width > 0 && height > 0 && tileWidth > 0 && tileHeight > 0 && tilesetColumns > 0 &&
           tilesetRows > 0 &&
           tiles.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
}

int Tilemap::GetTile(int x, int y) const noexcept {
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return 0;
    }
    return tiles[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x)];
}

void Tilemap::SetTile(int x, int y, int tile) noexcept {
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return;
    }
    tiles[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
          static_cast<std::size_t>(x)] = tile;
}

TilemapRenderer::~TilemapRenderer() { Destroy(); }

bool TilemapRenderer::Build(Render::RenderDevice &device, const Tilemap &tilemap,
                            const Render::Texture2D &tileset, int chunkSize) {
    Destroy();
    if (!device.IsValid() || !tilemap.IsValid() || !tileset.IsValid() || chunkSize <= 0) {
        Log::Error("[render2d] tilemap build rejected: invalid map, tileset, or chunk size");
        return false;
    }

    m_Layout = Render::VertexLayout({{0, 2, 0}, {1, 2, 8}, {2, 4, 16}}, 32);
    if (!m_Layout.IsValid() || !m_Shader.Create(kVertexShader, kFragmentShader)) {
        Log::Error("[render2d] tilemap shader/layout creation failed");
        Destroy();
        return false;
    }
    m_Tileset = &tileset;

    const int chunksX = (tilemap.width + chunkSize - 1) / chunkSize;
    const int chunksY = (tilemap.height + chunkSize - 1) / chunkSize;
    const float textureWidth = static_cast<float>(tileset.GetWidth());
    const float textureHeight = static_cast<float>(tileset.GetHeight());
    const std::size_t tileCount = static_cast<std::size_t>(tilemap.tilesetColumns) *
                                  static_cast<std::size_t>(tilemap.tilesetRows);

    for (int chunkY = 0; chunkY < chunksY; ++chunkY) {
        for (int chunkX = 0; chunkX < chunksX; ++chunkX) {
            std::vector<TileVertex> vertices;
            std::vector<std::uint32_t> indices;
            for (int y = chunkY * chunkSize; y < std::min((chunkY + 1) * chunkSize, tilemap.height);
                 ++y) {
                for (int x = chunkX * chunkSize;
                     x < std::min((chunkX + 1) * chunkSize, tilemap.width); ++x) {
                    const int tileId = tilemap.GetTile(x, y);
                    if (tileId == 0) {
                        continue;
                    }
                    const int tileIndex = tileId - tilemap.firstTileId;
                    if (tileIndex < 0 || static_cast<std::size_t>(tileIndex) >= tileCount) {
                        continue;
                    }
                    const int column = tileIndex % tilemap.tilesetColumns;
                    const int row = tileIndex / tilemap.tilesetColumns;
                    // P13: 1/64-texel inset for nearest-filtered tilesets prevents
                    // neighbouring-tile bleed from interpolation error (see SpriteBatch).
                    const float inset =
                        tileset.GetFilter() == Render::TextureFilter::Nearest ? 1.0f / 64.0f : 0.0f;
                    const float insetU = inset / textureWidth;
                    const float insetV = inset / textureHeight;
                    const float u0 =
                        static_cast<float>(column * tilemap.tileWidth) / textureWidth + insetU;
                    const float u1 =
                        static_cast<float>((column + 1) * tilemap.tileWidth) / textureWidth -
                        insetU;
                    const float v0 =
                        1.0f - static_cast<float>((row + 1) * tilemap.tileHeight) / textureHeight +
                        insetV;
                    const float v1 = 1.0f -
                                     static_cast<float>(row * tilemap.tileHeight) / textureHeight -
                                     insetV;
                    const float worldX = static_cast<float>(x * tilemap.tileWidth);
                    const float worldY = static_cast<float>(y * tilemap.tileHeight);
                    const std::uint32_t base = static_cast<std::uint32_t>(vertices.size());
                    const float tileWidth = static_cast<float>(tilemap.tileWidth);
                    const float tileHeight = static_cast<float>(tilemap.tileHeight);
                    vertices.push_back({worldX, worldY, u0, v1, 1.0f, 1.0f, 1.0f, 1.0f});
                    vertices.push_back(
                        {worldX + tileWidth, worldY, u1, v1, 1.0f, 1.0f, 1.0f, 1.0f});
                    vertices.push_back(
                        {worldX + tileWidth, worldY + tileHeight, u1, v0, 1.0f, 1.0f, 1.0f, 1.0f});
                    vertices.push_back(
                        {worldX, worldY + tileHeight, u0, v0, 1.0f, 1.0f, 1.0f, 1.0f});
                    indices.push_back(base + 0);
                    indices.push_back(base + 1);
                    indices.push_back(base + 2);
                    indices.push_back(base + 0);
                    indices.push_back(base + 2);
                    indices.push_back(base + 3);
                }
            }
            if (vertices.empty()) {
                continue;
            }
            Chunk chunk;
            if (!chunk.vertices.Create(vertices.data(), vertices.size() * sizeof(TileVertex)) ||
                !chunk.indices.Create(indices.data(), static_cast<std::uint32_t>(indices.size()))) {
                Log::Error("[render2d] tilemap chunk creation failed");
                Destroy();
                return false;
            }
            chunk.indexCount = static_cast<std::uint32_t>(indices.size());
            m_Chunks.push_back(std::move(chunk));
        }
    }

    if (m_Chunks.empty()) {
        Log::Warning("[render2d] tilemap contains no drawable tiles");
    }
    return true;
}

void TilemapRenderer::Destroy() noexcept {
    m_Chunks.clear();
    m_Shader.Destroy();
    m_Tileset = nullptr;
    m_LastDrawCalls = 0;
}

bool TilemapRenderer::IsValid() const noexcept {
    return m_Tileset != nullptr && m_Shader.IsValid() && !m_Chunks.empty();
}

void TilemapRenderer::Draw(Render::RenderDevice &device, const Camera2D &camera) {
    m_LastDrawCalls = 0;
    if (!device.IsValid() || m_Tileset == nullptr || !m_Shader.IsValid()) {
        return;
    }
    const Viewport viewport = camera.ComputeViewport();
    device.SetViewport(viewport.x, viewport.y, viewport.width, viewport.height);
    device.SetDepthTest(false);
    device.SetDepthWrite(false);
    device.SetBlendMode(Render::BlendMode::Alpha);
    device.SetUniformMat4(m_Shader, "uProjection", camera.GetProjection());
    device.SetUniformInt(m_Shader, "uTexture", 0);
    device.BindTexture(*m_Tileset, 0);
    for (const Chunk &chunk : m_Chunks) {
        device.Draw(chunk.vertices, m_Layout, m_Shader, Render::PrimitiveType::Triangles,
                    chunk.indexCount, &chunk.indices);
        ++m_LastDrawCalls;
    }
}

} // namespace Engine::Render2D
