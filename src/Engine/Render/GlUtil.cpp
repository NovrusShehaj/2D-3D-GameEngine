// GlUtil.cpp
// P06: every resource boundary checks GL errors and logs the failing operation.
#include "GlUtil.hpp"

#include "Engine/Core/Log.hpp"

#include <glad/gl.h>

namespace Engine::Render::Detail {

void ClearGlErrors() noexcept {
    // Bound the loop so a driver bug cannot hang the main thread here.
    for (int i = 0; i < 64; ++i) {
        if (glGetError() == GL_NO_ERROR) {
            return;
        }
    }
}

bool CheckGlError(const char *operation) noexcept {
    bool found = false;
    for (int i = 0; i < 64; ++i) {
        const GLenum error = glGetError();
        if (error == GL_NO_ERROR) {
            break;
        }
        found = true;
        Log::Error("[render] GL error ", static_cast<unsigned int>(error), " during ",
                   operation != nullptr ? operation : "unknown operation");
    }
    return found;
}

} // namespace Engine::Render::Detail
