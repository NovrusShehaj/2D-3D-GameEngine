// Shader.cpp
// P06: compile/link diagnostics with GLSL source-line context.
#include "Engine/Render/Shader.hpp"

#include "Engine/Core/Log.hpp"
#include "GlUtil.hpp"
#include "RenderCounters.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <cctype>
#include <climits>
#include <string>
#include <vector>

namespace Engine::Render {
namespace {

std::string GetShaderLog(GLuint shader) {
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    if (length <= 0) {
        return "no compiler log";
    }
    std::vector<char> buffer(static_cast<std::size_t>(length) + 1, '\0');
    GLsizei written = 0;
    glGetShaderInfoLog(shader, length, &written, buffer.data());
    if (written < 0) {
        written = 0;
    }
    return std::string(buffer.data(), static_cast<std::size_t>(written));
}

std::string GetProgramLog(GLuint program) {
    GLint length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    if (length <= 0) {
        return "no linker log";
    }
    std::vector<char> buffer(static_cast<std::size_t>(length) + 1, '\0');
    GLsizei written = 0;
    glGetProgramInfoLog(program, length, &written, buffer.data());
    if (written < 0) {
        written = 0;
    }
    return std::string(buffer.data(), static_cast<std::size_t>(written));
}

int ExtractErrorLine(const std::string &log) {
    for (std::size_t i = 0; i + 1 < log.size(); ++i) {
        if (log[i] != ':') {
            continue;
        }
        std::size_t j = i + 1;
        while (j < log.size() && std::isspace(static_cast<unsigned char>(log[j])) != 0) {
            ++j;
        }
        int line = 0;
        std::size_t digits = 0;
        while (j < log.size() && std::isdigit(static_cast<unsigned char>(log[j])) != 0) {
            line = line * 10 + (log[j] - '0');
            ++j;
            ++digits;
        }
        if (digits > 0 && line > 0) {
            return line;
        }
    }
    return 0;
}

void LogSourceContext(std::string_view source, const std::string &log, const char *stage) {
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (start <= source.size()) {
        const std::size_t end = source.find('\n', start);
        if (end == std::string_view::npos) {
            lines.push_back(source.substr(start));
            break;
        }
        lines.push_back(source.substr(start, end - start));
        start = end + 1;
    }

    const int errorLine = ExtractErrorLine(log);
    if (errorLine <= 0 || lines.empty()) {
        const std::size_t count = std::min<std::size_t>(lines.size(), 5);
        for (std::size_t i = 0; i < count; ++i) {
            Log::Error("  ", stage, ":", i + 1, ": ", lines[i]);
        }
        return;
    }

    const int lastLine = static_cast<int>(lines.size());
    const int first = std::max(1, errorLine - 2);
    const int last = std::min(lastLine, errorLine + 2);
    for (int line = first; line <= last; ++line) {
        Log::Error("  ", stage, ":", line, ": ", lines[static_cast<std::size_t>(line - 1)]);
    }
}

GLuint CompileStage(GLenum type, std::string_view source, const char *stage, std::string &error) {
    if (source.size() > static_cast<std::size_t>(INT_MAX)) {
        error = std::string(stage) + " shader source is too large";
        Log::Error(error);
        return 0;
    }

    const GLuint shader = glCreateShader(type);
    if (shader == 0) {
        error = std::string(stage) + " shader allocation failed";
        Log::Error(error);
        return 0;
    }

    const char *sourceData = source.data();
    const GLint sourceLength = static_cast<GLint>(source.size());
    glShaderSource(shader, 1, &sourceData, &sourceLength);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) {
        return shader;
    }

    const std::string log = GetShaderLog(shader);
    error = std::string(stage) + " shader compile failed: " + log;
    Log::Error("[render] ", stage, " shader compile failed: ", log);
    LogSourceContext(source, log, stage);
    glDeleteShader(shader);
    return 0;
}

} // namespace

Shader::~Shader() { Destroy(); }

Shader::Shader(Shader &&other) noexcept
    : m_Program(other.m_Program), m_Error(std::move(other.m_Error)) {
    other.m_Program = 0;
}

Shader &Shader::operator=(Shader &&other) noexcept {
    if (this != &other) {
        Destroy();
        m_Program = other.m_Program;
        m_Error = std::move(other.m_Error);
        other.m_Program = 0;
    }
    return *this;
}

// ENG-P3-001: a failed Create keeps the previous program (and never changes
// the bound program); GetError() describes the failure.
bool Shader::Create(std::string_view vertexSource, std::string_view fragmentSource) {
    m_Error.clear();

    if (vertexSource.empty() || fragmentSource.empty()) {
        m_Error = "vertex and fragment sources are required";
        Log::Error("[render] shader creation failed: ", m_Error);
        return false;
    }
    if (!Detail::IsContextLive()) {
        m_Error = "shader creation requires a live GL context";
        Log::Error("[render] ", m_Error);
        return false;
    }

    Detail::ClearGlErrors();
    std::string vertexError;
    const GLuint vertex = CompileStage(GL_VERTEX_SHADER, vertexSource, "vertex", vertexError);
    if (vertex == 0) {
        m_Error = vertexError;
        return false;
    }

    std::string fragmentError;
    const GLuint fragment =
        CompileStage(GL_FRAGMENT_SHADER, fragmentSource, "fragment", fragmentError);
    if (fragment == 0) {
        glDeleteShader(vertex);
        m_Error = fragmentError;
        return false;
    }

    const GLuint program = glCreateProgram();
    if (program == 0) {
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        m_Error = "program allocation failed";
        Log::Error("[render] shader creation failed: ", m_Error);
        return false;
    }

    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    glDeleteShader(vertex);
    glDeleteShader(fragment);

    if (linked != GL_TRUE) {
        const std::string log = GetProgramLog(program);
        m_Error = "program link failed: " + log;
        Log::Error("[render] program link failed: ", log);
        glDeleteProgram(program);
        return false;
    }

    if (Detail::CheckGlError("shader create")) {
        m_Error = "OpenGL error while creating shader";
        glDeleteProgram(program);
        return false;
    }

    if (m_Program != 0) {
        glDeleteProgram(m_Program);
        Detail::RemoveResource(Detail::ResourceKind::Program);
    }
    m_Program = program;
    Detail::AddResource(Detail::ResourceKind::Program);
    return true;
}

void Shader::Destroy() noexcept {
    if (m_Program != 0) {
        if (Detail::IsContextLive()) {
            glDeleteProgram(m_Program);
        } else {
            Detail::NoteOrphanedRelease();
        }
        m_Program = 0;
        Detail::RemoveResource(Detail::ResourceKind::Program);
    }
    m_Error.clear();
}

} // namespace Engine::Render
