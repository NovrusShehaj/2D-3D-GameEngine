// Shader.hpp
//
// P06: RAII GLSL program. Compilation/link failures are reported through the
// logger with source-line context and remain inspectable through GetError().
// A failed Create() never throws and keeps the previous program, if any
// (ENG-P3-001); a shader that never compiled stays invalid.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace Engine::Render {

class RenderDevice;

class Shader {
  public:
    Shader() noexcept = default;
    ~Shader();

    Shader(const Shader &) = delete;
    Shader &operator=(const Shader &) = delete;
    Shader(Shader &&other) noexcept;
    Shader &operator=(Shader &&other) noexcept;

    // Compiles and links a vertex/fragment pair. The current GL context must
    // belong to the main thread. Returns false and keeps the error on failure.
    bool Create(std::string_view vertexSource, std::string_view fragmentSource);
    void Destroy() noexcept;

    bool IsValid() const noexcept { return m_Program != 0; }
    const std::string &GetError() const noexcept { return m_Error; }

  private:
    friend class RenderDevice;

    std::uint32_t m_Program = 0;
    std::string m_Error;
};

} // namespace Engine::Render
