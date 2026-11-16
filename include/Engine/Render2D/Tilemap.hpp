// Tilemap.hpp
//
// P08: row-major tile data and a chunked static tilemap renderer.
#pragma once

#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"
#include "Engine/Render2D/Camera2D.hpp"

#include <cstdint>
#include <vector>

namespace Engine::Render2D {

struct Tilemap {
    int width = 0;
    int height = 0;
    int tileWidth = 0;
    int tileHeight = 0;
    int tilesetColumns = 0;
    int tilesetRows = 0;
    int firstTileId = 1;
    std::vector<int> tiles; // row-major; 0 is empty

    bool IsValid() const noexcept;
    int GetTile(int x, int y) const noexcept;
    void SetTile(int x, int y, int tile) noexcept;
};

class TilemapRenderer {
  public:
    TilemapRenderer() noexcept = default;
    ~TilemapRenderer();

    TilemapRenderer(const TilemapRenderer &) = delete;
    TilemapRenderer &operator=(const TilemapRenderer &) = delete;

    bool Build(Render::RenderDevice &device, const Tilemap &tilemap,
               const Render::Texture2D &tileset, int chunkSize = 16);
    void Destroy() noexcept;
    bool IsValid() const noexcept;

    void Draw(Render::RenderDevice &device, const Camera2D &camera);

    std::uint64_t GetLastDrawCallCount() const noexcept { return m_LastDrawCalls; }
    std::size_t GetChunkCount() const noexcept { return m_Chunks.size(); }

  private:
    struct Chunk {
        Render::VertexBuffer vertices;
        Render::IndexBuffer indices;
        std::uint32_t indexCount = 0;
    };

    Render::Shader m_Shader;
    Render::VertexLayout m_Layout;
    std::vector<Chunk> m_Chunks;
    const Render::Texture2D *m_Tileset = nullptr;
    std::uint64_t m_LastDrawCalls = 0;
};

} // namespace Engine::Render2D
