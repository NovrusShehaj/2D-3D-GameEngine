// GlUtil.hpp (internal)
// P06: contained GL error translation for resource creation and draw calls.
#pragma once

namespace Engine::Render::Detail {

void ClearGlErrors() noexcept;

// Logs every pending GL error and returns true when at least one was found.
bool CheckGlError(const char *operation) noexcept;

} // namespace Engine::Render::Detail
