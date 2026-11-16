// RenderCounters.hpp (internal)
// P06: process-wide live GL object accounting. Main-thread only, but atomic so
// accidental cross-thread diagnostics cannot corrupt the count.
#pragma once

#include <cstdint>

namespace Engine::Render::Detail {

enum class ResourceKind : std::uint32_t {
    Program = 0,
    Buffer,
    Texture,
    Framebuffer,
    Renderbuffer,
    VertexArray,
    Query,
    Count
};

void AddResource(ResourceKind kind) noexcept;
void RemoveResource(ResourceKind kind) noexcept;
std::uint64_t GetLiveResourceCount() noexcept;

} // namespace Engine::Render::Detail
