#include "Engine/Render3D/Renderer3D.hpp"
#include "../Render/RenderCounters.hpp"
#include "Engine/Render3D/LightClusters.hpp"
#include "Engine/Render3D/OcclusionCulling.hpp"
#include "Shaders.hpp"
#include "Validation.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <glad/gl.h>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>
namespace Engine::Render3D {
namespace {
using Kind = Render::Detail::ResourceKind;
struct Object {
    GLuint id = 0;
    Kind kind;
    explicit Object(Kind k) : kind(k) {
        switch (k) {
        case Kind::Buffer:
            glGenBuffers(1, &id);
            break;
        case Kind::Texture:
            glGenTextures(1, &id);
            break;
        case Kind::Framebuffer:
            glGenFramebuffers(1, &id);
            break;
        case Kind::VertexArray:
            glGenVertexArrays(1, &id);
            break;
        case Kind::Query:
            glGenQueries(1, &id);
            break;
        case Kind::Program:
            id = glCreateProgram();
            break;
        default:
            throw std::logic_error("unsupported GL object");
        }
        if (!id)
            throw std::runtime_error("GL allocation failed");
        Render::Detail::AddResource(kind);
    }
    ~Object() { Reset(); }
    Object(const Object &) = delete;
    Object &operator=(const Object &) = delete;
    Object(Object &&o) noexcept : id(o.id), kind(o.kind) { o.id = 0; }
    Object &operator=(Object &&o) noexcept {
        if (this != &o) {
            Reset();
            id = o.id;
            kind = o.kind;
            o.id = 0;
        }
        return *this;
    }
    void Reset() {
        if (!id)
            return;
        switch (kind) {
        case Kind::Buffer:
            glDeleteBuffers(1, &id);
            break;
        case Kind::Texture:
            glDeleteTextures(1, &id);
            break;
        case Kind::Framebuffer:
            glDeleteFramebuffers(1, &id);
            break;
        case Kind::VertexArray:
            glDeleteVertexArrays(1, &id);
            break;
        case Kind::Query:
            glDeleteQueries(1, &id);
            break;
        case Kind::Program:
            glDeleteProgram(id);
            break;
        default:
            break;
        }
        Render::Detail::RemoveResource(kind);
        id = 0;
    }
};
struct State {
    GLint program = 0, vao = 0, array = 0, read = 0, draw = 0, viewport[4]{}, active = 0,
          unpack = 0, pack = 0, depthFunc = 0, cullFace = 0, frontFace = 0, blendSrcRGB = 0,
          blendDstRGB = 0, blendSrcA = 0, blendDstA = 0, blendEqRGB = 0, blendEqA = 0;
    GLboolean depthMask = GL_TRUE, colorMask[4]{};
    GLfloat clearColor[4]{};
    GLdouble clearDepth = 1;
    std::array<GLboolean, 7> enabled{};
    std::array<GLenum, 7> flags{{GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_SCISSOR_TEST,
                                 GL_FRAMEBUFFER_SRGB, GL_POLYGON_OFFSET_FILL,
                                 GL_TEXTURE_CUBE_MAP_SEAMLESS}};
    struct Bindings {
        GLint two = 0, cube = 0, array = 0, sampler = 0, buffer = 0;
    };
    std::array<Bindings, 16> textures;
    State() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack);
        glGetIntegerv(GL_PACK_ALIGNMENT, &pack);
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
        glGetDoublev(GL_DEPTH_CLEAR_VALUE, &clearDepth);
        glGetIntegerv(GL_CULL_FACE_MODE, &cullFace);
        glGetIntegerv(GL_FRONT_FACE, &frontFace);
        glGetIntegerv(GL_BLEND_SRC_RGB, &blendSrcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &blendDstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendSrcA);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blendDstA);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &blendEqRGB);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blendEqA);
        for (std::size_t i = 0; i < flags.size(); ++i)
            enabled[i] = glIsEnabled(flags[i]);
        for (std::size_t i = 0; i < textures.size(); ++i) {
            glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
            auto &t = textures[i];
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &t.two);
            glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &t.cube);
            glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &t.array);
            glGetIntegerv(GL_SAMPLER_BINDING, &t.sampler);
            glGetIntegerv(GL_TEXTURE_BINDING_BUFFER, &t.buffer);
        }
    }
    ~State() {
        glUseProgram(static_cast<GLuint>(program));
        glBindVertexArray(static_cast<GLuint>(vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw));
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        glPixelStorei(GL_UNPACK_ALIGNMENT, unpack);
        glPixelStorei(GL_PACK_ALIGNMENT, pack);
        glDepthFunc(static_cast<GLenum>(depthFunc));
        glDepthMask(depthMask);
        glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
        glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
        glClearDepth(clearDepth);
        glCullFace(static_cast<GLenum>(cullFace));
        glFrontFace(static_cast<GLenum>(frontFace));
        glBlendFuncSeparate(static_cast<GLenum>(blendSrcRGB), static_cast<GLenum>(blendDstRGB),
                            static_cast<GLenum>(blendSrcA), static_cast<GLenum>(blendDstA));
        glBlendEquationSeparate(static_cast<GLenum>(blendEqRGB), static_cast<GLenum>(blendEqA));
        for (std::size_t i = 0; i < flags.size(); ++i) {
            if (enabled[i])
                glEnable(flags[i]);
            else
                glDisable(flags[i]);
        }
        for (std::size_t i = 0; i < textures.size(); ++i) {
            glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
            auto t = textures[i];
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(t.two));
            glBindTexture(GL_TEXTURE_CUBE_MAP, static_cast<GLuint>(t.cube));
            glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(t.array));
            glBindSampler(static_cast<GLuint>(i), static_cast<GLuint>(t.sampler));
            glBindTexture(GL_TEXTURE_BUFFER, static_cast<GLuint>(t.buffer));
        }
        glActiveTexture(static_cast<GLenum>(active));
    }
};
void CheckGL(const char *what) {
    const auto error = glGetError();
    if (error != GL_NO_ERROR)
        throw std::runtime_error(std::string(what) + ": GL error " + std::to_string(error));
}
// Resource construction must not force a driver round trip: with Mesa's
// threaded dispatch (glthread, on by default) a glGetError or most state
// queries wait for the driver thread to drain all queued work, which stalled
// OpenWorld cell streaming by 2-3 ms. Mesh and untextured Model construction
// therefore save/restore only the bindings they change, with queries glthread
// answers on the calling thread, and defer the GL error check to the next
// Render (which synchronizes anyway). Owner-thread only, like all of Render3D.
bool g_UncheckedUploads = false;
void CheckDeferredUploads() {
    if (!g_UncheckedUploads)
        return;
    g_UncheckedUploads = false;
    CheckGL("mesh/model upload (reported by the next render)");
}
struct BufferBindings {
    GLint vao = 0, array = 0;
    BufferBindings() {
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array);
    }
    ~BufferBindings() {
        glBindVertexArray(static_cast<GLuint>(vao));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array));
    }
    BufferBindings(const BufferBindings &) = delete;
    BufferBindings &operator=(const BufferBindings &) = delete;
};
// Anisotropic filtering support, queried once (one GL implementation per process).
float MaxAnisotropy() {
    static const float cached = [] {
        GLint count = 0;
        glGetIntegerv(GL_NUM_EXTENSIONS, &count);
        for (GLint i = 0; i < count; ++i) {
            const auto *name =
                reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, static_cast<GLuint>(i)));
            if (name && (std::strcmp(name, "GL_EXT_texture_filter_anisotropic") == 0 ||
                         std::strcmp(name, "GL_ARB_texture_filter_anisotropic") == 0)) {
                GLfloat value = 1;
                glGetFloatv(0x84FF, &value);
                return std::max(1.0f, float(value));
            }
        }
        return 0.0f; // unsupported
    }();
    return cached;
}
struct Program {
    Object object{Kind::Program};
    Program(const char *vertex, const char *fragment) {
        std::vector<GLuint> shaders;
        try {
            const std::array<std::pair<GLenum, const char *>, 2> stages{
                {{GL_VERTEX_SHADER, vertex}, {GL_FRAGMENT_SHADER, fragment}}};
            for (auto pair : stages) {
                GLuint shader = glCreateShader(static_cast<GLenum>(pair.first));
                shaders.push_back(shader);
                glShaderSource(shader, 1, &pair.second, nullptr);
                glCompileShader(shader);
                GLint ok = 0;
                glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
                if (!ok) {
                    char message[4096]{};
                    glGetShaderInfoLog(shader, 4096, nullptr, message);
                    throw std::runtime_error(message);
                }
                glAttachShader(object.id, shader);
            }
            glLinkProgram(object.id);
            GLint ok = 0;
            glGetProgramiv(object.id, GL_LINK_STATUS, &ok);
            if (!ok) {
                char message[4096]{};
                glGetProgramInfoLog(object.id, 4096, nullptr, message);
                throw std::runtime_error(message);
            }
            for (auto shader : shaders) {
                glDetachShader(object.id, shader);
                glDeleteShader(shader);
            }
        } catch (...) {
            for (auto shader : shaders)
                glDeleteShader(shader);
            throw;
        }
    }
    void Use() const { glUseProgram(object.id); }
    GLint Location(const std::string &name) const {
        auto it = locations.find(name);
        if (it == locations.end())
            it = locations.emplace(name, glGetUniformLocation(object.id, name.c_str())).first;
        return it->second;
    }
    mutable std::map<std::string, GLint> locations;
    void Set(const std::string &n, int v) const { glUniform1i(Location(n), v); }
    void Set(const std::string &n, float v) const { glUniform1f(Location(n), v); }
    void Set(const std::string &n, Vec3 v) const { glUniform3f(Location(n), v.x, v.y, v.z); }
    void Set(const std::string &n, const Mat4 &v) const {
        glUniformMatrix4fv(Location(n), 1, GL_FALSE, v.m);
    }
    void Vec4(const std::string &n, float a, float b, float c, float d) const {
        glUniform4f(Location(n), a, b, c, d);
    }
};
void Texture2D(GLuint texture, int width, int height, GLenum internal, GLenum format, GLenum type,
               const void *pixels = nullptr) {
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internal), width, height, 0, format, type,
                 pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
void Bind(GLuint unit, GLenum target, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindSampler(unit, 0);
    glBindTexture(target, texture);
}
void Complete() {
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("incomplete 3D framebuffer");
}
struct Target {
    Object fbo{Kind::Framebuffer}, color{Kind::Texture};
    std::unique_ptr<Object> depth;
    int width = 0, height = 0;
    Target(int w, int h, bool hdr, bool withDepth)
        : Target(w, h, hdr ? GL_RGBA16F : GL_RGBA8, hdr ? GL_FLOAT : GL_UNSIGNED_BYTE, withDepth) {}
    Target(int w, int h, GLenum internal, GLenum type, bool withDepth) : width(w), height(h) {
        Texture2D(color.id, width, height, internal, GL_RGBA, type);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo.id);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color.id, 0);
        if (withDepth) {
            depth = std::make_unique<Object>(Kind::Texture);
            Texture2D(depth->id, width, height, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT,
                      GL_UNSIGNED_INT);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth->id,
                                   0);
        }
        Complete();
    }
};
float Determinant(const Mat4 &m) {
    return m.m[0] * (m.m[5] * m.m[10] - m.m[9] * m.m[6]) -
           m.m[4] * (m.m[1] * m.m[10] - m.m[9] * m.m[2]) +
           m.m[8] * (m.m[1] * m.m[6] - m.m[5] * m.m[2]);
}
void Affine(const Mat4 &m) {
    for (float v : m.m)
        if (!std::isfinite(v))
            throw std::invalid_argument("nonfinite transform");
    if (std::abs(m.m[3]) + std::abs(m.m[7]) + std::abs(m.m[11]) > 1e-6f ||
        std::abs(m.m[15] - 1) > 1e-6f || std::abs(Determinant(m)) < 1e-9f)
        throw std::invalid_argument("singular/non-affine model");
}
std::string At(const char *name, std::size_t i) {
    return std::string(name) + "[" + std::to_string(i) + "]";
}
} // namespace
struct GPUInstance {
    Mat4 transform;
    GLint palette = -1;
    GLint padding[3]{};
};
struct Mesh::Impl {
    Object vao{Kind::VertexArray}, vertices{Kind::Buffer}, indices{Kind::Buffer},
        instances{Kind::Buffer};
    Bounds3D bounds;
    GLsizei count = 0;
};
Mesh::Mesh(const MeshData &data) {
    BufferBindings bindings; // the element binding is VAO state
    if (data.vertices.empty() || data.vertices.size() > 2000000 || data.indices.empty() ||
        data.indices.size() > 6000000 || data.indices.size() % 3)
        throw std::invalid_argument("invalid mesh");
    auto p = std::make_unique<Impl>();
    for (auto &v : data.vertices) {
        if (!IsFinite(v.position) || !IsFinite(v.normal))
            throw std::invalid_argument("nonfinite mesh");
        p->bounds.Include(v.position);
    }
    for (auto index : data.indices)
        if (index >= data.vertices.size())
            throw std::invalid_argument("mesh index out of bounds");
    glBindVertexArray(p->vao.id);
    glBindBuffer(GL_ARRAY_BUFFER, p->vertices.id);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)),
                 data.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p->indices.id);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(data.indices.size() * sizeof(std::uint32_t)),
                 data.indices.data(), GL_STATIC_DRAW);
    const std::size_t offsets[] = {offsetof(Vertex, position), offsetof(Vertex, normal),
                                   offsetof(Vertex, uv), offsetof(Vertex, uv1),
                                   offsetof(Vertex, color)};
    const GLint sizes[] = {3, 3, 2, 2, 4};
    for (GLuint i = 0; i < 5; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                              reinterpret_cast<const void *>(offsets[i]));
    }
    glEnableVertexAttribArray(9);
    glVertexAttribIPointer(9, 4, GL_UNSIGNED_SHORT, static_cast<GLsizei>(sizeof(Vertex)),
                           reinterpret_cast<const void *>(offsetof(Vertex, joints)));
    glEnableVertexAttribArray(10);
    glVertexAttribPointer(10, 4, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vertex)),
                          reinterpret_cast<const void *>(offsetof(Vertex, weights)));
    glBindBuffer(GL_ARRAY_BUFFER, p->instances.id);
    glEnableVertexAttribArray(11);
    glVertexAttribIPointer(11, 1, GL_INT, static_cast<GLsizei>(sizeof(GPUInstance)),
                           reinterpret_cast<const void *>(offsetof(GPUInstance, palette)));
    glVertexAttribDivisor(11, 1);
    for (GLuint i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(5 + i);
        glVertexAttribPointer(
            5 + i, 4, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(GPUInstance)),
            reinterpret_cast<const void *>(static_cast<std::uintptr_t>(i * 4 * sizeof(float))));
        glVertexAttribDivisor(5 + i, 1);
    }
    p->count = static_cast<GLsizei>(data.indices.size());
    g_UncheckedUploads = true;
    m_Impl = std::move(p);
}
Mesh::~Mesh() = default;
Mesh::Mesh(Mesh &&) noexcept = default;
Mesh &Mesh::operator=(Mesh &&) noexcept = default;
Bounds3D Mesh::GetBounds() const { return m_Impl ? m_Impl->bounds : Bounds3D{}; }
struct Model::Impl {
    std::vector<Mesh> meshes;
    std::vector<Material> materials;
    std::vector<std::size_t> materialIndices;
    Animation::Rig rig;
    std::vector<std::vector<Bounds3D>> jointBounds;
    std::vector<std::size_t> jointCounts;
    std::vector<ModelNode> nodes;
    std::vector<std::size_t> roots;
    std::vector<std::unique_ptr<Object>> textures;
    std::vector<std::array<GLuint, 5>> materialTextures;
};
Model::Model(const ModelData &data, float anisotropy) {
    if (!std::isfinite(anisotropy) || anisotropy < 1)
        throw std::invalid_argument("invalid anisotropy");
    bool textured = false;
    for (const auto &m : data.materials)
        for (const auto &t : m.textures)
            textured = textured || t.image >= 0;
    // Only texture uploads change texture/unpack state; untextured models
    // (e.g. streamed terrain) stay free of synchronizing queries.
    std::optional<State> state;
    if (textured)
        state.emplace();
    auto p = std::make_unique<Impl>();
    p->materials = data.materials;
    p->rig = data.rig;
    p->nodes = data.nodes;
    p->roots = data.roots;
    for (auto &mesh : data.meshes) {
        if (mesh.material >= p->materials.size())
            throw std::invalid_argument("invalid mesh material");
        std::vector<Bounds3D> jointBounds(128);
        for (const auto &v : mesh.vertices)
            for (std::size_t j = 0; j < 4; ++j) {
                if (!std::isfinite(v.weights[j]) || v.weights[j] < 0 || v.joints[j] >= 128)
                    throw std::invalid_argument("invalid GPU skin weight/joint");
                if (v.weights[j] > 0)
                    jointBounds[v.joints[j]].Include(v.position);
            }
        std::size_t jointCount = 0;
        for (std::size_t j = 0; j < jointBounds.size(); ++j)
            if (jointBounds[j].IsValid())
                jointCount = j + 1;
        p->jointCounts.push_back(jointCount);
        p->jointBounds.push_back(std::move(jointBounds));
        p->meshes.emplace_back(mesh);
        p->materialIndices.push_back(mesh.material);
    }
    const float maxAnisotropy = textured ? MaxAnisotropy() : 0.0f;
    const bool hasAnisotropy = maxAnisotropy > 0;
    using Key = std::tuple<int, bool, int, int, int, int>;
    std::map<Key, GLuint> cache;
    for (const auto &m : p->materials) {
        std::array<GLuint, 5> slots{};
        Detail::ValidateMaterial(m);
        for (std::size_t i = 0; i < 5; ++i) {
            const auto &v = m.textures[i];
            if (v.image < 0)
                continue;
            if (static_cast<std::size_t>(v.image) >= data.images.size())
                throw std::invalid_argument("invalid texture image");
            const auto &image = data.images[static_cast<std::size_t>(v.image)];
            if (image.width <= 0 || image.height <= 0 || image.width > 8192 ||
                image.height > 8192 ||
                image.rgba.size() != static_cast<std::size_t>(image.width) *
                                         static_cast<std::size_t>(image.height) * 4)
                throw std::invalid_argument("invalid image");
            const bool srgb = i == 0 || i == 4;
            const Key key{v.image, srgb, v.wrapS, v.wrapT, v.minFilter, v.magFilter};
            auto it = cache.find(key);
            if (it != cache.end()) {
                slots[i] = it->second;
                continue;
            }
            if ((v.wrapS != 10497 && v.wrapS != 33071 && v.wrapS != 33648) ||
                (v.wrapT != 10497 && v.wrapT != 33071 && v.wrapT != 33648) ||
                (v.magFilter != 9728 && v.magFilter != 9729) ||
                (v.minFilter != 9728 && v.minFilter != 9729 &&
                 (v.minFilter < 9984 || v.minFilter > 9987)))
                throw std::invalid_argument("invalid sampler");
            auto texture = std::make_unique<Object>(Kind::Texture);
            Bind(0, GL_TEXTURE_2D, texture->id);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, image.width,
                         image.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.rgba.data());
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, v.minFilter);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, v.magFilter);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, v.wrapS);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, v.wrapT);
            if (hasAnisotropy && v.minFilter == 9987 && v.magFilter == 9729)
                glTexParameterf(GL_TEXTURE_2D, 0x84FE, std::min(anisotropy, maxAnisotropy));
            slots[i] = texture->id;
            cache[key] = texture->id;
            p->textures.push_back(std::move(texture));
        }
        p->materialTextures.push_back(slots);
    }
    if (textured)
        CheckGL("model upload"); // already synchronized by the state guard
    else
        g_UncheckedUploads = true;
    m_Impl = std::move(p);
}
Model::~Model() = default;
Model::Model(Model &&) noexcept = default;
Model &Model::operator=(Model &&) noexcept = default;
std::size_t Model::GetMeshCount() const { return m_Impl ? m_Impl->meshes.size() : 0; }
std::vector<Instance> Model::Instances(Mat4 root, const Animation::Pose *pose) const {
    Affine(root);
    std::vector<Instance> out;
    if (!m_Impl)
        return out;
    const auto &p = *m_Impl;
    if (p.nodes.empty()) {
        for (std::size_t i = 0; i < p.meshes.size(); ++i)
            out.push_back({this, i, root});
        return out;
    }
    ModelData hierarchy;
    hierarchy.nodes = p.nodes;
    Animation::Pose rest;
    const Animation::Pose *sample = pose;
    if (!sample && !p.rig.rest.empty()) {
        rest = Animation::RestPose(p.rig);
        sample = &rest;
    }
    if (sample && sample->world.size() != p.nodes.size())
        throw std::invalid_argument("model pose size");
    for (std::size_t i = 0; i < p.nodes.size(); ++i) {
        std::size_t n = i, steps = 0;
        bool active = false;
        for (;;) {
            if (std::find(p.roots.begin(), p.roots.end(), n) != p.roots.end()) {
                active = true;
                break;
            }
            const auto parent = p.nodes[n].parent;
            if (parent < 0)
                break;
            n = static_cast<std::size_t>(parent);
            if (n >= p.nodes.size() || ++steps > p.nodes.size())
                throw std::invalid_argument("invalid model hierarchy");
        }
        if (active)
            for (auto mesh : p.nodes[i].meshes) {
                if (mesh >= p.meshes.size())
                    throw std::invalid_argument("invalid node mesh");
                Instance instance{this, mesh,
                                  root * (sample ? sample->world[i] : hierarchy.WorldTransform(i))};
                if (p.nodes[i].skin >= 0) {
                    if (!sample)
                        throw std::invalid_argument("skin pose missing");
                    instance.skinMatrices =
                        std::make_shared<const std::vector<Mat4>>(Animation::SkinMatrices(
                            p.rig, *sample, static_cast<std::size_t>(p.nodes[i].skin), i));
                    for (std::size_t j = 0; j < instance.skinMatrices->size(); ++j)
                        if (p.jointBounds[mesh][j].IsValid())
                            for (auto corner : p.jointBounds[mesh][j]
                                                   .Transformed((*instance.skinMatrices)[j])
                                                   .Corners())
                                instance.animatedBounds.Include(corner);
                }
                out.push_back(std::move(instance));
            }
    }
    return out;
}
Bounds3D Model::GetBounds(Mat4 root) const {
    Bounds3D bounds;
    for (const auto &instance : Instances(root))
        for (auto p :
             m_Impl->meshes[instance.mesh].GetBounds().Transformed(instance.transform).Corners())
            bounds.Include(p);
    return bounds;
}
std::array<Cascade, 3> BuildCascades(const Camera3D &camera, Vec3 lightDirection, int resolution,
                                     float lambda) {
    (void)camera.ViewProjection();
    if (resolution < 1 || !std::isfinite(lambda) || lambda < 0 || lambda > 1)
        throw std::invalid_argument("invalid cascades");
    const Vec3 direction = Normalize(lightDirection);
    std::array<Cascade, 3> result;
    float previous = camera.nearPlane;
    for (std::size_t i = 0; i < 3; ++i) {
        const float p = static_cast<float>(i + 1) / 3;
        const float far =
            lambda * camera.nearPlane * std::pow(camera.farPlane / camera.nearPlane, p) +
            (1 - lambda) * (camera.nearPlane + (camera.farPlane - camera.nearPlane) * p);
        const auto corners = camera.SliceCorners(previous, far);
        Vec3 center;
        for (auto c : corners)
            center += c;
        center = center / 8;
        float radius = 0;
        for (auto c : corners)
            radius = std::max(radius, Length(c - center));
        radius = std::ceil(radius * 16) / 16;
        const auto view = LookAt(center - direction * (radius + 10), center,
                                 std::abs(direction.y) > 0.95f ? Vec3{0, 0, 1} : Vec3{0, 1, 0});
        Bounds3D b;
        for (auto c : corners)
            b.Include(TransformPoint(view, c));
        const float texel = 2 * radius / static_cast<float>(resolution);
        const auto c = TransformPoint(view, center);
        const float x = std::floor(c.x / texel) * texel, y = std::floor(c.y / texel) * texel;
        const auto projection = Mat4::Orthographic(x - radius, x + radius, y - radius, y + radius,
                                                   std::max(0.01f, -b.max.z - 10), -b.min.z + 10);
        Mat4 shadow = projection * view;
        const auto origin = TransformPoint(shadow, {});
        const float units = static_cast<float>(resolution) / 2;
        shadow.m[12] += (std::round(origin.x * units) - origin.x * units) / units;
        shadow.m[13] += (std::round(origin.y * units) - origin.y * units) / units;
        result[i] = {shadow, far};
        previous = far;
    }
    return result;
}
namespace {
struct Item {
    const Instance *instance = nullptr;
    Bounds3D bounds;
    bool reversed = false;
    GLint palette = -1;
};
struct Prepared {
    std::vector<Item> all, visible, blended;
};
// Shadowed spots use the uniform path (shadow lookups need uniform control
// flow for derivatives); every other light is clustered.
struct LightSplit {
    std::vector<SpotLight> shadowSpots;
    Lighting clustered;
    std::array<Mat4, 4> spotVP{};
};
std::string ScreenSpaceSource(const char *body) {
    return std::string("#version 330 core\n") + Shaders::ScreenSpaceCommon + body;
}
constexpr GLuint kProbeUnit = 11, kAoUnit = 13, kLightUnit = 14, kClusterUnit = 15;
} // namespace
const char *FrameStatistics::PassName(std::size_t pass) {
    static constexpr const char *names[] = {
        "shadows", "prepass", "ambient-occlusion", "opaque", "reflections", "fog", "post"};
    return pass < 7 ? names[pass] : "unknown";
}
struct Renderer3D::Impl {
    Program debug{Shaders::DebugVertex, Shaders::DebugFragment};
    Object paletteBuffer{Kind::Buffer}, paletteTexture{Kind::Texture}, debugVAO{Kind::VertexArray},
        debugBuffer{Kind::Buffer};
    Program pbr{Shaders::Mesh, Shaders::PBR}, shadow{Shaders::Mesh, Shaders::Shadow},
        post{Shaders::Fullscreen, Shaders::Post}, ibl{Shaders::Fullscreen, Shaders::IBL},
        sky{Shaders::Fullscreen, Shaders::Sky}, prepass{Shaders::Mesh, Shaders::Prepass},
        ssao{Shaders::Fullscreen, ScreenSpaceSource(Shaders::SSAO).c_str()},
        ssr{Shaders::Fullscreen, ScreenSpaceSource(Shaders::SSR).c_str()},
        fog{Shaders::Fullscreen, Shaders::Fog};
    Object fullscreen{Kind::VertexArray}, shadowFbo{Kind::Framebuffer}, dirDepth{Kind::Texture},
        spotDepth{Kind::Texture}, environment{Kind::Texture}, irradiance{Kind::Texture},
        prefiltered{Kind::Texture}, brdf{Kind::Texture}, envFbo{Kind::Framebuffer};
    Object lightBuffer{Kind::Buffer}, lightTexture{Kind::Texture}, clusterBuffer{Kind::Buffer},
        clusterTexture{Kind::Texture};
    struct Timer {
        std::vector<Object> marks;
        bool pending = false;
        std::uint64_t frame = 0;
        Timer() {
            for (int i = 0; i < 8; ++i)
                marks.emplace_back(Kind::Query);
        }
    };
    std::array<Timer, 4> timers;
    std::unique_ptr<Target> hdr, blurA, blurB, mapped, output, gbuffer, aoRaw, aoBlur, ssrTarget,
        scratch, fogHalf;
    struct Probe {
        Vec3 center, halfExtents;
        int faceSize = 64;
        bool captured = false;
        Object capture{Kind::Texture}, prefiltered{Kind::Texture}, fbo{Kind::Framebuffer},
            depth{Kind::Texture};
    };
    std::vector<std::unique_ptr<Probe>> probes;
    OcclusionBuffer occlusion{256, 128};
    int width = 0, height = 0, shadowResolution = 0;
    std::uint64_t frame = 0, lastGPUFrame = 0;
    double lastGPU = 0;
    std::array<double, 7> lastPasses{};
    bool hasGPU = false;
    void ShadowStorage(int resolution) {
        if (resolution == shadowResolution)
            return;
        const std::array<std::pair<GLuint, int>, 2> arrays{{{dirDepth.id, 3}, {spotDepth.id, 4}}};
        for (auto pair : arrays) {
            Bind(0, GL_TEXTURE_2D_ARRAY, pair.first);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, resolution, resolution,
                         pair.second, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        shadowResolution = resolution;
    }
    void Fullscreen() const {
        glBindVertexArray(fullscreen.id);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    int HalfWidth() const { return std::max(1, width / 2); }
    int HalfHeight() const { return std::max(1, height / 2); }
    // Lazily allocated screen-space targets (released by Resize).
    void ScreenTargets(bool prepassNeeded, bool aoNeeded, bool ssrNeeded, bool fogNeeded) {
        if (prepassNeeded && !gbuffer)
            gbuffer = std::make_unique<Target>(width, height, GL_RGBA16F, GL_FLOAT, true);
        // Ambient occlusion and fog are evaluated at half resolution.
        if (aoNeeded && !aoRaw) {
            aoRaw = std::make_unique<Target>(HalfWidth(), HalfHeight(), false, false);
            aoBlur = std::make_unique<Target>(HalfWidth(), HalfHeight(), false, false);
        }
        if (ssrNeeded && !ssrTarget)
            ssrTarget = std::make_unique<Target>(width, height, true, false);
        if (fogNeeded && !scratch) {
            scratch = std::make_unique<Target>(width, height, true, false);
            fogHalf = std::make_unique<Target>(HalfWidth(), HalfHeight(), true, false);
        }
        CheckGL("screen-space targets");
    }
    void Convolve(GLuint source, GLuint irradianceTarget, GLuint prefilteredTarget) {
        ibl.Use();
        ibl.Set("environment", 0);
        Bind(0, GL_TEXTURE_CUBE_MAP, source);
        glBindFramebuffer(GL_FRAMEBUFFER, envFbo.id);
        for (int type = 0; type < 2; ++type) {
            const auto texture = type == 0 ? irradianceTarget : prefilteredTarget;
            if (!texture)
                continue;
            Bind(1, GL_TEXTURE_CUBE_MAP, texture);
            const int levels = type == 0 ? 1 : 6;
            for (int level = 0; level < levels; ++level) {
                const int n = type == 0 ? 16 : std::max(1, 32 >> level);
                for (int face = 0; face < 6; ++face)
                    glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face), level,
                                 GL_RGB16F, n, n, 0, GL_RGB, GL_FLOAT, nullptr);
            }
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER,
                            type == 0 ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, levels - 1);
            for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
                glTexParameteri(GL_TEXTURE_CUBE_MAP, static_cast<GLenum>(axis), GL_CLAMP_TO_EDGE);
            for (int level = 0; level < levels; ++level) {
                const int n = type == 0 ? 16 : std::max(1, 32 >> level);
                glViewport(0, 0, n, n);
                ibl.Set("mode", type);
                ibl.Set("roughness", static_cast<float>(level) / 5);
                for (int face = 0; face < 6; ++face) {
                    glFramebufferTexture2D(
                        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                        GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face), texture, level);
                    Complete();
                    ibl.Set("face", face);
                    Fullscreen();
                }
            }
        }
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    }
    Prepared Prepare(const Camera3D &camera, const std::vector<Instance> &instances,
                     const RenderSettings &settings, FrameStatistics &stats, bool occlude) {
        const auto vp = camera.ViewProjection();
        const Frustum frustum(vp);
        Prepared out;
        std::vector<Mat4> palette;
        for (auto &instance : instances) {
            if (!instance.model || !instance.model->m_Impl ||
                instance.mesh >= instance.model->m_Impl->meshes.size())
                throw std::invalid_argument("invalid draw instance");
            Affine(instance.transform);
            const auto &model = *instance.model->m_Impl;
            Item item{&instance,
                      (instance.animatedBounds.IsValid() ? instance.animatedBounds
                                                         : model.meshes[instance.mesh].GetBounds())
                          .Transformed(instance.transform),
                      Determinant(instance.transform) < 0};
            if (instance.skinMatrices) {
                if (instance.skinMatrices->empty() || instance.skinMatrices->size() > 128 ||
                    instance.skinMatrices->size() < model.jointCounts[instance.mesh] ||
                    instance.skinMatrices->size() > 16384 - palette.size())
                    throw std::invalid_argument("skin palette capacity");
                item.palette = static_cast<GLint>(palette.size());
                for (const auto &m : *instance.skinMatrices) {
                    for (float v : m.m)
                        if (!std::isfinite(v))
                            throw std::invalid_argument("nonfinite skin matrix");
                    palette.push_back(m);
                }
            }
            if (instance.occluder.IsValid() && !IsFinite(instance.occluder.min))
                throw std::invalid_argument("invalid occluder bounds");
            out.all.push_back(item);
        }
        std::vector<const Item *> inFrustum;
        for (auto &item : out.all)
            if (!settings.culling || frustum.Intersects(item.bounds))
                inFrustum.push_back(&item);
            else
                ++stats.culled;
        if (occlude && settings.occlusionCulling) {
            const auto start = std::chrono::steady_clock::now();
            occlusion.Begin(vp);
            std::vector<std::pair<float, const Item *>> occluders;
            for (auto *item : inFrustum)
                if (item->instance->occluder.IsValid())
                    occluders.push_back(
                        {Length((item->bounds.min + item->bounds.max) / 2 - camera.position),
                         item});
            std::sort(occluders.begin(), occluders.end(),
                      [](const auto &a, const auto &b) { return a.first < b.first; });
            for (std::size_t i = 0; i < occluders.size() && i < 128; ++i)
                occlusion.AddOccluder(occluders[i].second->instance->occluder,
                                      occluders[i].second->instance->transform);
            occlusion.Finish();
            std::vector<const Item *> kept;
            for (auto *item : inFrustum)
                if (occlusion.IsVisible(item->bounds))
                    kept.push_back(item);
                else
                    ++stats.occlusionCulled;
            inFrustum.swap(kept);
            stats.occluders = occlusion.GetStatistics().occluders;
            stats.occlusionCpuMilliseconds =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
        }
        for (auto *item : inFrustum) {
            ++stats.visible;
            const auto &model = *item->instance->model->m_Impl;
            const auto &material = model.materials[model.materialIndices[item->instance->mesh]];
            if (material.alphaMode == AlphaMode::Blend)
                out.blended.push_back(*item);
            else
                out.visible.push_back(*item);
        }
        if (palette.empty())
            palette.push_back(Mat4{});
        glBindBuffer(GL_ARRAY_BUFFER, paletteBuffer.id);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(palette.size() * sizeof(Mat4)),
                     palette.data(), GL_STREAM_DRAW);
        Bind(10, GL_TEXTURE_BUFFER, paletteTexture.id);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, paletteBuffer.id);
        for (auto *program : {&pbr, &shadow, &prepass}) {
            program->Use();
            program->Set("jointPalette", 10);
        }
        return out;
    }
    void Material(const Program &program, const Item &item) const {
        const auto &model = *item.instance->model->m_Impl;
        const auto index = model.materialIndices[item.instance->mesh];
        const auto &m = model.materials[index];
        program.Vec4("baseColor", m.baseColor.r, m.baseColor.g, m.baseColor.b, m.baseColor.a);
        program.Set("alphaMode", static_cast<int>(m.alphaMode));
        program.Set("alphaCutoff", m.alphaCutoff);
        program.Set("metallic", m.metallic);
        program.Set("roughness", m.roughness);
        program.Set("emissive", m.emissive);
        program.Set("normalScale", m.normalScale);
        program.Set("occlusionStrength", m.occlusionStrength);
        program.Set("unlit", m.unlit ? 1 : 0);
        for (std::size_t i = 0; i < 5; ++i) {
            const auto &v = m.textures[i];
            Bind(static_cast<GLuint>(i), GL_TEXTURE_2D, model.materialTextures[index][i]);
            program.Set("tex" + std::to_string(i), static_cast<int>(i));
            program.Set(At("hasTex", i), v.image >= 0 ? 1 : 0);
            program.Set(At("coord", i), v.texCoord);
            program.Vec4(At("uvTransform", i), v.scale.x, v.scale.y, v.offset.x, v.offset.y);
            program.Set(At("uvRotation", i), v.rotation);
        }
        if (m.doubleSided)
            glDisable(GL_CULL_FACE);
        else
            glEnable(GL_CULL_FACE);
        glFrontFace(item.reversed ? GL_CW : GL_CCW);
    }
    enum class Pass { Shadow, Prepass, Main };
    void Draw(const Program &program, const std::vector<Item> &items, Pass pass,
              const RenderSettings &settings, FrameStatistics &stats) const {
        using Key = std::tuple<const Model *, std::size_t, bool, std::size_t>;
        std::map<Key, std::vector<const Item *>> groups;
        std::size_t serial = 0;
        for (const auto &item : items)
            groups[{item.instance->model, item.instance->mesh, item.reversed,
                    settings.instancing ? 0 : ++serial}]
                .push_back(&item);
        for (const auto &[key, group] : groups) {
            (void)key;
            const auto &item = *group.front();
            const auto &mesh = *item.instance->model->m_Impl->meshes[item.instance->mesh].m_Impl;
            Material(program, item);
            std::vector<GPUInstance> matrices;
            matrices.reserve(group.size());
            for (auto *i : group)
                matrices.push_back({i->instance->transform, i->palette, {0, 0, 0}});
            glBindVertexArray(mesh.vao.id);
            glBindBuffer(GL_ARRAY_BUFFER, mesh.instances.id);
            glBufferData(GL_ARRAY_BUFFER,
                         static_cast<GLsizeiptr>(matrices.size() * sizeof(GPUInstance)),
                         matrices.data(), GL_STREAM_DRAW);
            glDrawElementsInstanced(GL_TRIANGLES, mesh.count, GL_UNSIGNED_INT, nullptr,
                                    static_cast<GLsizei>(matrices.size()));
            if (pass == Pass::Shadow)
                ++stats.shadowDrawCalls;
            else if (pass == Pass::Prepass)
                ++stats.postDrawCalls;
            else {
                ++stats.drawCalls;
                stats.instances += matrices.size();
                for (const auto *drawItem : group)
                    if (drawItem->palette >= 0)
                        ++stats.skinnedInstances;
                stats.triangles += static_cast<std::uint64_t>(mesh.count / 3) * matrices.size();
            }
        }
    }
    void UploadClusters(const LightClusters &c) {
        std::vector<float> lights;
        lights.reserve(std::max<std::size_t>(1, c.lights.size()) * 16);
        for (const auto &l : c.lights)
            lights.insert(lights.end(),
                          {l.position.x, l.position.y, l.position.z, l.range, l.color.x, l.color.y,
                           l.color.z, l.spot, l.direction.x, l.direction.y, l.direction.z,
                           l.cosInner, l.cosOuter, static_cast<float>(l.shadowLayer), 0, 0});
        if (lights.empty())
            lights.assign(16, 0);
        std::vector<std::uint32_t> data(c.ClusterCount());
        for (std::size_t i = 0; i < data.size(); ++i)
            data[i] = (c.offsets[i] << 8) | std::min<std::uint32_t>(255, c.counts[i]);
        data.insert(data.end(), c.indices.begin(), c.indices.end());
        glBindBuffer(GL_TEXTURE_BUFFER, lightBuffer.id);
        glBufferData(GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(lights.size() * sizeof(float)),
                     lights.data(), GL_STREAM_DRAW);
        Bind(kLightUnit, GL_TEXTURE_BUFFER, lightTexture.id);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, lightBuffer.id);
        glBindBuffer(GL_TEXTURE_BUFFER, clusterBuffer.id);
        glBufferData(GL_TEXTURE_BUFFER,
                     static_cast<GLsizeiptr>(data.size() * sizeof(std::uint32_t)), data.data(),
                     GL_STREAM_DRAW);
        Bind(kClusterUnit, GL_TEXTURE_BUFFER, clusterTexture.id);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_R32UI, clusterBuffer.id);
        glBindBuffer(GL_TEXTURE_BUFFER, 0);
    }
    struct MainPassArgs {
        const Camera3D *camera;
        const Lighting *lighting;
        const LightSplit *lights;
        const std::array<Cascade, 3> *cascades;
        const RenderSettings *settings;
        GLuint fbo = 0;
        int width = 0, height = 0;
        bool shadows = false, ambientOcclusion = false, probes = false;
        const std::vector<DebugLine3D> *debugLines = nullptr;
    };
    void MainPass(const Prepared &prep, const MainPassArgs &a, FrameStatistics &stats) {
        const auto &camera = *a.camera;
        const auto &settings = *a.settings;
        const auto &lighting = *a.lighting;
        const auto vp = camera.ViewProjection(), view = camera.View();
        glBindFramebuffer(GL_FRAMEBUFFER, a.fbo);
        glViewport(0, 0, a.width, a.height);
        glDisable(GL_BLEND);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (settings.skybox) {
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            sky.Use();
            sky.Set("inverseVP", Inverse(vp));
            sky.Set("eye", camera.position);
            Bind(0, GL_TEXTURE_CUBE_MAP, environment.id);
            sky.Set("environment", 0);
            Fullscreen();
            ++stats.postDrawCalls;
        }
        glEnable(GL_DEPTH_TEST);
        pbr.Use();
        pbr.Set("vp", vp);
        pbr.Set("view", view);
        pbr.Set("eye", camera.position);
        pbr.Set("sunDirection", Normalize(lighting.sun.direction));
        pbr.Set("sunColor", lighting.sun.color * lighting.sun.intensity);
        pbr.Set("ambient", lighting.ambientIntensity);
        pbr.Set("shadows", a.shadows ? 1 : 0);
        pbr.Set("bias", settings.shadowBias);
        pbr.Set("slopeBias", settings.shadowSlopeBias);
        pbr.Set("wetness", settings.wetness);
        const auto &cascades = *a.cascades;
        pbr.Set("cascadeFar",
                Vec3{cascades[0].farDistance, cascades[1].farDistance, cascades[2].farDistance});
        for (std::size_t i = 0; i < 3; ++i)
            pbr.Set(At("cascadeVP", i), cascades[i].viewProjection);
        const auto &split = *a.lights;
        const auto &uniformPoints =
            settings.clusteredLighting ? std::vector<PointLight>{} : lighting.points;
        pbr.Set("pointCount", static_cast<int>(uniformPoints.size()));
        for (std::size_t i = 0; i < uniformPoints.size(); ++i) {
            const auto &l = uniformPoints[i];
            pbr.Set(At("pointPosition", i), l.position);
            pbr.Set(At("pointColor", i), l.color * l.intensity);
            pbr.Set(At("pointRange", i), l.range);
        }
        pbr.Set("spotCount", static_cast<int>(split.shadowSpots.size()));
        for (std::size_t i = 0; i < split.shadowSpots.size(); ++i) {
            const auto &l = split.shadowSpots[i];
            pbr.Set(At("spotPosition", i), l.position);
            pbr.Set(At("spotDirection", i), Normalize(l.direction));
            pbr.Set(At("spotColor", i), l.color * l.intensity);
            pbr.Vec4(At("spotParams", i), std::cos(l.innerAngle), std::cos(l.outerAngle), l.range,
                     0);
            pbr.Set(At("spotShadows", i), l.shadow && a.shadows ? 1 : 0);
            pbr.Set(At("spotVP", i), split.spotVP[i]);
        }
        // Clusters (built for this camera/target).
        pbr.Set("clustered", settings.clusteredLighting ? 1 : 0);
        LightClusters clusters;
        if (settings.clusteredLighting) {
            const auto start = std::chrono::steady_clock::now();
            clusters = BuildLightClusters(camera, split.clustered);
            stats.clusterCpuMilliseconds +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            stats.clusterReferences = clusters.references;
            stats.maxLightsPerCluster = clusters.maxPerCluster;
            stats.clusterOverflow = clusters.overflow;
        } else {
            clusters.offsets.assign(clusters.ClusterCount(), 0);
            clusters.counts.assign(clusters.ClusterCount(), 0);
        }
        UploadClusters(clusters);
        const float logRatio = std::log(clusters.farPlane / clusters.nearPlane);
        const float slices = static_cast<float>(clusters.config.slices);
        glUniform3i(pbr.Location("clusterDims"), clusters.config.tilesX, clusters.config.tilesY,
                    clusters.config.slices);
        glUniform2f(pbr.Location("clusterDepth"), slices / logRatio,
                    -slices * std::log(clusters.nearPlane) / logRatio);
        glUniform2f(pbr.Location("viewportSize"), static_cast<float>(a.width),
                    static_cast<float>(a.height));
        pbr.Set("clusterCount", static_cast<int>(clusters.ClusterCount()));
        pbr.Set("lightData", static_cast<int>(kLightUnit));
        pbr.Set("clusterData", static_cast<int>(kClusterUnit));
        // Ambient occlusion and probes.
        pbr.Set("ssao", a.ambientOcclusion ? 1 : 0);
        Bind(kAoUnit, GL_TEXTURE_2D, a.ambientOcclusion ? aoBlur->color.id : 0);
        pbr.Set("aoTex", static_cast<int>(kAoUnit));
        int probeCount = 0;
        for (std::size_t i = 0; i < 2; ++i) {
            const Probe *probe =
                a.probes && i < probes.size() && probes[i]->captured ? probes[i].get() : nullptr;
            Bind(kProbeUnit + static_cast<GLuint>(i), GL_TEXTURE_CUBE_MAP,
                 probe ? probe->prefiltered.id : 0);
            pbr.Set(i == 0 ? "probe0" : "probe1", static_cast<int>(kProbeUnit + i));
            if (!probe)
                continue;
            const auto slot = static_cast<std::size_t>(probeCount++);
            pbr.Set(At("probeMin", slot), probe->center - probe->halfExtents);
            pbr.Set(At("probeMax", slot), probe->center + probe->halfExtents);
            pbr.Set(At("probeCenter", slot), probe->center);
            if (slot != i) // keep sampler/slot order aligned
                Bind(kProbeUnit + static_cast<GLuint>(slot), GL_TEXTURE_CUBE_MAP,
                     probe->prefiltered.id);
        }
        pbr.Set("probeCount", probeCount);
        stats.probes = static_cast<std::uint64_t>(probeCount);
        Bind(5, GL_TEXTURE_2D_ARRAY, dirDepth.id);
        pbr.Set("dirDepth", 5);
        Bind(6, GL_TEXTURE_2D_ARRAY, spotDepth.id);
        pbr.Set("spotDepth", 6);
        Bind(7, GL_TEXTURE_CUBE_MAP, irradiance.id);
        pbr.Set("irradiance", 7);
        Bind(8, GL_TEXTURE_CUBE_MAP, prefiltered.id);
        pbr.Set("prefiltered", 8);
        Bind(9, GL_TEXTURE_2D, brdf.id);
        pbr.Set("brdf", 9);
        Draw(pbr, prep.visible, Pass::Main, settings, stats);
        auto blended = prep.blended;
        std::stable_sort(blended.begin(), blended.end(), [&](const Item &x, const Item &y) {
            return Length((x.bounds.min + x.bounds.max) / 2 - camera.position) >
                   Length((y.bounds.min + y.bounds.max) / 2 - camera.position);
        });
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (auto &item : blended)
            Draw(pbr, {item}, Pass::Main, settings, stats);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        if (a.debugLines && !a.debugLines->empty()) {
            const auto &debugLines = *a.debugLines;
            if (debugLines.size() > 1000000)
                throw std::invalid_argument("debug line capacity");
            std::vector<float> vertices;
            vertices.reserve(debugLines.size() * 12);
            for (const auto &l : debugLines) {
                if (!IsFinite(l.from) || !IsFinite(l.to) || !IsFinite(l.color))
                    throw std::invalid_argument("debug line values");
                for (auto v : {l.from, l.to})
                    vertices.insert(vertices.end(),
                                    {v.x, v.y, v.z, l.color.x, l.color.y, l.color.z});
            }
            glEnable(GL_DEPTH_TEST);
            debug.Use();
            debug.Set("vp", vp);
            glBindVertexArray(debugVAO.id);
            glBindBuffer(GL_ARRAY_BUFFER, debugBuffer.id);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                         vertices.data(), GL_STREAM_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, nullptr);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<const void *>(12));
            glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(debugLines.size() * 2));
            ++stats.debugDrawCalls;
            glDisable(GL_DEPTH_TEST);
        }
    }
};
namespace {
void ValidateFrame(const std::vector<Instance> &instances, const Lighting &lighting,
                   const RenderSettings &settings) {
    const bool clustered = settings.clusteredLighting;
    if (instances.size() > 100000 || lighting.points.size() > (clustered ? 1024u : 8u) ||
        lighting.spots.size() > (clustered ? 256u : 4u) || settings.shadowResolution < 64 ||
        settings.shadowResolution > 4096)
        throw std::invalid_argument("3D scene limits");
    const float scalars[] = {settings.exposure,
                             settings.bloomThreshold,
                             settings.bloomStrength,
                             settings.saturation,
                             settings.shadowBias,
                             settings.shadowSlopeBias,
                             lighting.sun.intensity,
                             lighting.ambientIntensity,
                             settings.aoRadius,
                             settings.aoIntensity,
                             settings.ssrIntensity,
                             settings.ssrMaxDistance,
                             settings.ssrMaxRoughness,
                             settings.fogDensity,
                             settings.fogHeightFalloff,
                             settings.fogSunScattering,
                             settings.fogMaxDistance,
                             settings.wetness,
                             settings.rain,
                             settings.time};
    for (float x : scalars)
        if (!std::isfinite(x) || x < 0)
            throw std::invalid_argument("invalid render setting/light");
    if (!IsFinite(settings.lift) || !IsFinite(settings.gamma) || !IsFinite(settings.gain) ||
        settings.gamma.x <= 0 || settings.gamma.y <= 0 || settings.gamma.z <= 0 ||
        !IsFinite(lighting.sun.color) || !IsFinite(settings.fogColor) ||
        !std::isfinite(settings.fogBaseHeight) || !std::isfinite(settings.fogAnisotropy) ||
        std::abs(settings.fogAnisotropy) >= .99f || settings.fogSteps < 4 ||
        settings.fogSteps > 128 || settings.wetness > 1 || settings.rain > 1 ||
        settings.aoRadius <= 0 || settings.ssrMaxDistance <= 0 || settings.ssrMaxRoughness > 1 ||
        settings.fogMaxDistance <= 0)
        throw std::invalid_argument("invalid colour grade/screen-space setting");
}
LightSplit SplitLights(const Lighting &lighting, const RenderSettings &settings) {
    LightSplit split;
    for (const auto &light : lighting.points)
        if (!IsFinite(light.position) || !IsFinite(light.color) ||
            !std::isfinite(light.intensity) || light.intensity < 0 || !std::isfinite(light.range) ||
            light.range <= 0)
            throw std::invalid_argument("invalid point light");
    for (const auto &light : lighting.spots) {
        if (!IsFinite(light.position) || !IsFinite(light.color) ||
            !std::isfinite(light.intensity) || light.intensity < 0 || !std::isfinite(light.range) ||
            light.range <= 0.05f || !std::isfinite(light.innerAngle) ||
            !std::isfinite(light.outerAngle) || light.innerAngle < 0 ||
            light.outerAngle <= light.innerAngle || light.outerAngle >= 1.55f ||
            !IsFinite(light.direction))
            throw std::invalid_argument("invalid spotlight");
        if (!settings.clusteredLighting || (light.shadow && split.shadowSpots.size() < 4))
            split.shadowSpots.push_back(light);
        else
            split.clustered.spots.push_back(light);
    }
    if (settings.clusteredLighting)
        split.clustered.points = lighting.points;
    for (std::size_t i = 0; i < split.shadowSpots.size(); ++i) {
        const auto &light = split.shadowSpots[i];
        const auto d = Normalize(light.direction);
        split.spotVP[i] = Perspective(light.outerAngle * 2, 1, 0.05f, light.range) *
                          LookAt(light.position, light.position + d,
                                 std::abs(d.y) > 0.95f ? Vec3{0, 0, 1} : Vec3{0, 1, 0});
    }
    return split;
}
} // namespace
Renderer3D::Renderer3D(int width, int height) {
    State state;
    auto p = std::make_unique<Impl>();
    CheckGL("3D programs");
    m_Impl = std::move(p);
    Resize(width, height);
    std::vector<Vec3> sky(6 * 16 * 16);
    for (std::size_t face = 0; face < 6; ++face)
        for (std::size_t i = 0; i < 256; ++i)
            sky[face * 256 + i] =
                face == 2 ? Vec3{0.7f, 0.85f, 1.2f}
                          : (face == 3 ? Vec3{0.08f, 0.06f, 0.04f} : Vec3{0.25f, 0.35f, 0.5f});
    SetEnvironment(16, sky);
}
Renderer3D::~Renderer3D() = default;
void Renderer3D::Resize(int width, int height) {
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > 16000000)
        throw std::invalid_argument("invalid 3D target dimensions");
    State state;
    auto &p = *m_Impl;
    auto hdr = std::make_unique<Target>(width, height, true, true),
         a = std::make_unique<Target>(width, height, true, false),
         b = std::make_unique<Target>(width, height, true, false),
         mapped = std::make_unique<Target>(width, height, false, false),
         output = std::make_unique<Target>(width, height, false, false);
    CheckGL("3D targets");
    p.hdr = std::move(hdr);
    p.blurA = std::move(a);
    p.blurB = std::move(b);
    p.mapped = std::move(mapped);
    p.output = std::move(output);
    p.gbuffer.reset();
    p.aoRaw.reset();
    p.aoBlur.reset();
    p.ssrTarget.reset();
    p.scratch.reset();
    p.fogHalf.reset();
    p.width = width;
    p.height = height;
}
int Renderer3D::GetWidth() const { return m_Impl->width; }
int Renderer3D::GetHeight() const { return m_Impl->height; }
void Renderer3D::SetEnvironment(int size, const std::vector<Vec3> &radiance) {
    if (size < 1 || size > 2048 ||
        radiance.size() != 6 * static_cast<std::size_t>(size) * static_cast<std::size_t>(size))
        throw std::invalid_argument("invalid cube radiance");
    for (auto c : radiance)
        if (!IsFinite(c) || c.x < 0 || c.y < 0 || c.z < 0)
            throw std::invalid_argument("invalid radiance");
    State state;
    auto &p = *m_Impl;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    Bind(0, GL_TEXTURE_CUBE_MAP, p.environment.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int face = 0; face < 6; ++face)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face), 0, GL_RGB16F, size,
                     size, 0, GL_RGB, GL_FLOAT,
                     radiance.data() + static_cast<std::size_t>(face) *
                                           static_cast<std::size_t>(size) *
                                           static_cast<std::size_t>(size));
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        glTexParameteri(GL_TEXTURE_CUBE_MAP, static_cast<GLenum>(axis), GL_CLAMP_TO_EDGE);
    p.Convolve(p.environment.id, p.irradiance.id, p.prefiltered.id);
    glBindFramebuffer(GL_FRAMEBUFFER, p.envFbo.id);
    Bind(1, GL_TEXTURE_2D, p.brdf.id);
    Texture2D(p.brdf.id, 64, 64, GL_RG16F, GL_RG, GL_FLOAT);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, p.brdf.id, 0);
    Complete();
    glViewport(0, 0, 64, 64);
    p.ibl.Use();
    p.ibl.Set("mode", 2);
    p.Fullscreen();
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    CheckGL("environment convolution");
}
std::size_t Renderer3D::AddReflectionProbe(Vec3 center, Vec3 halfExtents, int faceSize) {
    auto &p = *m_Impl;
    if (!IsFinite(center) || !IsFinite(halfExtents) || halfExtents.x <= 0 || halfExtents.y <= 0 ||
        halfExtents.z <= 0 || faceSize < 8 || faceSize > 512)
        throw std::invalid_argument("invalid reflection probe");
    if (p.probes.size() >= 2)
        throw std::length_error("at most two reflection probes");
    State state;
    auto probe = std::make_unique<Impl::Probe>();
    probe->center = center;
    probe->halfExtents = halfExtents;
    probe->faceSize = faceSize;
    CheckGL("reflection probe");
    p.probes.push_back(std::move(probe));
    return p.probes.size() - 1;
}
void Renderer3D::CaptureReflectionProbe(std::size_t index, const std::vector<Instance> &instances,
                                        const Lighting &lighting, const RenderSettings &settings) {
    auto &p = *m_Impl;
    if (index >= p.probes.size())
        throw std::invalid_argument("invalid reflection probe");
    ValidateFrame(instances, lighting, settings);
    auto &probe = *p.probes[index];
    State state;
    RenderSettings capture = settings;
    capture.shadows = capture.ambientOcclusion = capture.screenSpaceReflections =
        capture.volumetricFog = capture.occlusionCulling = false;
    const auto split = SplitLights(lighting, capture);
    const int n = probe.faceSize;
    Bind(0, GL_TEXTURE_CUBE_MAP, probe.capture.id);
    for (int face = 0; face < 6; ++face)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face), 0, GL_RGBA16F, n,
                     n, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        glTexParameteri(GL_TEXTURE_CUBE_MAP, static_cast<GLenum>(axis), GL_CLAMP_TO_EDGE);
    Texture2D(probe.depth.id, n, n, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClearDepth(1);
    glBlendEquation(GL_FUNC_ADD);
    glCullFace(GL_BACK);
    static const Vec3 directions[6] = {{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
                                       {0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
    static const Vec3 ups[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1},
                                {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
    FrameStatistics stats;
    std::array<Cascade, 3> cascades{};
    for (int face = 0; face < 6; ++face) {
        Camera3D camera;
        camera.position = probe.center;
        camera.target = probe.center + directions[face];
        camera.up = ups[face];
        camera.verticalFov = 3.14159265f / 2;
        camera.aspect = 1;
        camera.nearPlane = .05f;
        camera.farPlane = 300;
        const auto prep = p.Prepare(camera, instances, capture, stats, false);
        glBindFramebuffer(GL_FRAMEBUFFER, probe.fbo.id);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<GLenum>(face),
                               probe.capture.id, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, probe.depth.id,
                               0);
        Complete();
        Impl::MainPassArgs args{&camera, &lighting, &split, &cascades, &capture, probe.fbo.id,
                                n,       n,         false,  false,     false,    nullptr};
        p.MainPass(prep, args, stats);
    }
    Bind(0, GL_TEXTURE_CUBE_MAP, probe.capture.id);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    p.Convolve(probe.capture.id, 0, probe.prefiltered.id);
    probe.captured = true;
    CheckGL("reflection probe capture");
}
void Renderer3D::ClearReflectionProbes() {
    State state;
    m_Impl->probes.clear();
}
std::size_t Renderer3D::GetReflectionProbeCount() const { return m_Impl->probes.size(); }
FrameStatistics Renderer3D::Render(const Camera3D &camera, const std::vector<Instance> &instances,
                                   const Lighting &lighting, const RenderSettings &settings,
                                   const std::vector<DebugLine3D> &debugLines) {
    const auto start = std::chrono::steady_clock::now();
    ValidateCamera(camera);
    ValidateFrame(instances, lighting, settings);
    const auto split = SplitLights(lighting, settings);
    const auto cascades = BuildCascades(camera, lighting.sun.direction, settings.shadowResolution,
                                        settings.cascadeLambda);
    FrameStatistics stats;
    stats.submitted = instances.size();
    stats.lights = lighting.points.size() + lighting.spots.size();
    State state;
    CheckDeferredUploads();
    auto &p = *m_Impl;
    ++p.frame;
    for (auto &timer : p.timers)
        if (timer.pending) {
            GLint available = 0;
            glGetQueryObjectiv(timer.marks[7].id, GL_QUERY_RESULT_AVAILABLE, &available);
            if (available) {
                std::array<GLuint64, 8> t{};
                for (std::size_t i = 0; i < 8; ++i)
                    glGetQueryObjectui64v(timer.marks[i].id, GL_QUERY_RESULT, &t[i]);
                if (timer.frame >= p.lastGPUFrame) {
                    p.lastGPU = static_cast<double>(t[7] - t[0]) / 1000000;
                    for (std::size_t i = 0; i < 7; ++i)
                        p.lastPasses[i] = static_cast<double>(t[i + 1] - t[i]) / 1000000;
                    p.lastGPUFrame = timer.frame;
                    p.hasGPU = true;
                }
                timer.pending = false;
            }
        }
    auto &timer = p.timers[static_cast<std::size_t>(p.frame % p.timers.size())];
    const bool timing = !timer.pending;
    const auto mark = [&](std::size_t i) {
        if (timing)
            glQueryCounter(timer.marks[i].id, GL_TIMESTAMP);
    };
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClearDepth(1);
    glBlendEquation(GL_FUNC_ADD);
    glCullFace(GL_BACK);
    mark(0);
    const auto prep = p.Prepare(camera, instances, settings, stats, true);
    const auto view = camera.View(), projection = camera.Projection(), vp = camera.ViewProjection();
    if (settings.shadows) {
        p.ShadowStorage(settings.shadowResolution);
        p.shadow.Use();
        p.shadow.Set("view", view);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glBindFramebuffer(GL_FRAMEBUFFER, p.shadowFbo.id);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glViewport(0, 0, settings.shadowResolution, settings.shadowResolution);
        glClearDepth(1);
        auto depth = [&](GLuint texture, int layer, const Mat4 &lightVP) {
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, texture, 0, layer);
            Complete();
            glClear(GL_DEPTH_BUFFER_BIT);
            p.shadow.Set("vp", lightVP);
            std::vector<Item> casters;
            const Frustum lightFrustum(lightVP);
            for (auto &item : prep.all)
                if (item.instance->castShadows && lightFrustum.Intersects(item.bounds)) {
                    const auto &model = *item.instance->model->m_Impl;
                    if (model.materials[model.materialIndices[item.instance->mesh]].alphaMode !=
                        AlphaMode::Blend)
                        casters.push_back(item);
                }
            p.Draw(p.shadow, casters, Impl::Pass::Shadow, settings, stats);
        };
        for (int i = 0; i < 3; ++i)
            depth(p.dirDepth.id, i, cascades[static_cast<std::size_t>(i)].viewProjection);
        for (std::size_t i = 0; i < split.shadowSpots.size(); ++i)
            if (split.shadowSpots[i].shadow)
                depth(p.spotDepth.id, static_cast<int>(i), split.spotVP[i]);
    }
    mark(1);
    const bool prepassNeeded = settings.ambientOcclusion || settings.screenSpaceReflections;
    p.ScreenTargets(prepassNeeded, settings.ambientOcclusion, settings.screenSpaceReflections,
                    settings.volumetricFog);
    const auto screenUniforms = [&](const Program &program) {
        program.Set("depthTex", 0);
        program.Set("normalTex", 1);
        program.Set("projection", projection);
        program.Set("inverseProjection", Inverse(projection));
        Bind(0, GL_TEXTURE_2D, p.gbuffer->depth->id);
        Bind(1, GL_TEXTURE_2D, p.gbuffer->color.id);
    };
    if (prepassNeeded) {
        glBindFramebuffer(GL_FRAMEBUFFER, p.gbuffer->fbo.id);
        glViewport(0, 0, p.width, p.height);
        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
        glClearColor(0, 0, 1, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        p.prepass.Use();
        p.prepass.Set("vp", vp);
        p.prepass.Set("view", view);
        p.prepass.Set("wetness", settings.wetness);
        p.Draw(p.prepass, prep.visible, Impl::Pass::Prepass, settings, stats);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
    }
    mark(2);
    if (settings.ambientOcclusion) {
        glDisable(GL_BLEND);
        glBindFramebuffer(GL_FRAMEBUFFER, p.aoRaw->fbo.id);
        glViewport(0, 0, p.HalfWidth(), p.HalfHeight());
        p.ssao.Use();
        screenUniforms(p.ssao);
        p.ssao.Set("mode", 0);
        p.ssao.Set("radius", settings.aoRadius);
        p.ssao.Set("intensity", settings.aoIntensity);
        p.ssao.Set("source", 2);
        Bind(2, GL_TEXTURE_2D, 0);
        p.Fullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, p.aoBlur->fbo.id);
        Bind(2, GL_TEXTURE_2D, p.aoRaw->color.id);
        p.ssao.Set("mode", 1);
        p.Fullscreen();
        stats.postDrawCalls += 2;
    }
    mark(3);
    Impl::MainPassArgs args{&camera,
                            &lighting,
                            &split,
                            &cascades,
                            &settings,
                            p.hdr->fbo.id,
                            p.width,
                            p.height,
                            settings.shadows,
                            settings.ambientOcclusion,
                            settings.reflectionProbes,
                            &debugLines};
    p.MainPass(prep, args, stats);
    mark(4);
    if (settings.screenSpaceReflections) {
        glDisable(GL_BLEND);
        glBindFramebuffer(GL_FRAMEBUFFER, p.ssrTarget->fbo.id);
        glViewport(0, 0, p.width, p.height);
        p.ssr.Use();
        screenUniforms(p.ssr);
        p.ssr.Set("colorTex", 2);
        Bind(2, GL_TEXTURE_2D, p.hdr->color.id);
        p.ssr.Set("maxDistance", settings.ssrMaxDistance);
        p.ssr.Set("intensity", settings.ssrIntensity);
        p.ssr.Set("maxRoughness", std::max(settings.ssrMaxRoughness, .01f));
        p.ssr.Set("steps", 48);
        p.Fullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, p.hdr->fbo.id);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        p.post.Use();
        p.post.Set("source", 0);
        p.post.Set("mode", 4);
        Bind(0, GL_TEXTURE_2D, p.ssrTarget->color.id);
        p.Fullscreen();
        glDisable(GL_BLEND);
        stats.postDrawCalls += 2;
    }
    mark(5);
    GLuint postSource = p.hdr->color.id;
    if (settings.volumetricFog) {
        glDisable(GL_BLEND);
        glBindFramebuffer(GL_FRAMEBUFFER, p.fogHalf->fbo.id);
        glViewport(0, 0, p.HalfWidth(), p.HalfHeight());
        p.fog.Use();
        p.fog.Set("mode", 0);
        p.fog.Set("fogTex", 3);
        p.fog.Set("colorTex", 0);
        p.fog.Set("depthTex", 1);
        p.fog.Set("dirDepth", 2);
        Bind(0, GL_TEXTURE_2D, p.hdr->color.id);
        Bind(1, GL_TEXTURE_2D, p.hdr->depth->id);
        Bind(2, GL_TEXTURE_2D_ARRAY, p.dirDepth.id);
        p.fog.Set("inverseVP", Inverse(vp));
        for (std::size_t i = 0; i < 3; ++i)
            p.fog.Set(At("cascadeVP", i), cascades[i].viewProjection);
        p.fog.Set("cascadeFar",
                  Vec3{cascades[0].farDistance, cascades[1].farDistance, cascades[2].farDistance});
        p.fog.Set("eye", camera.position);
        p.fog.Set("forward", Normalize(camera.target - camera.position));
        p.fog.Set("sunDirection", Normalize(lighting.sun.direction));
        p.fog.Set("sunColor", lighting.sun.color * lighting.sun.intensity);
        p.fog.Set("fogColor", settings.fogColor);
        p.fog.Set("density", settings.fogDensity);
        p.fog.Set("falloff", settings.fogHeightFalloff);
        p.fog.Set("baseHeight", settings.fogBaseHeight);
        p.fog.Set("anisotropy", settings.fogAnisotropy);
        p.fog.Set("sunScattering", settings.fogSunScattering);
        p.fog.Set("maxDistance", settings.fogMaxDistance);
        p.fog.Set("ambient", lighting.ambientIntensity * 2);
        p.fog.Set("steps", settings.fogSteps);
        p.fog.Set("shadows", settings.shadows ? 1 : 0);
        p.Fullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, p.scratch->fbo.id);
        glViewport(0, 0, p.width, p.height);
        Bind(3, GL_TEXTURE_2D, p.fogHalf->color.id);
        p.fog.Set("mode", 1);
        p.Fullscreen();
        stats.postDrawCalls += 2;
        postSource = p.scratch->color.id;
    }
    mark(6);
    glDisable(GL_BLEND);
    p.post.Use();
    p.post.Set("source", 0);
    p.post.Set("bloomTex", 1);
    p.post.Set("threshold", settings.bloomThreshold);
    p.post.Set("exposure", settings.exposure);
    p.post.Set("bloomStrength", settings.bloom ? settings.bloomStrength : 0.0f);
    p.post.Set("lift", settings.lift);
    p.post.Set("gamma", settings.gamma);
    p.post.Set("gain", settings.gain);
    p.post.Set("saturation", settings.saturation);
    p.post.Set("rain", settings.rain);
    p.post.Set("time", settings.time);
    auto post = [&](const Target &target, GLuint source, int mode) {
        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo.id);
        glViewport(0, 0, p.width, p.height);
        Bind(0, GL_TEXTURE_2D, source);
        p.post.Set("mode", mode);
        p.Fullscreen();
        ++stats.postDrawCalls;
    };
    if (settings.bloom) {
        post(*p.blurA, postSource, 0);
        for (int i = 0; i < 6; ++i) {
            glUniform2f(p.post.Location("direction"), i % 2 == 0 ? 1.0f : 0.0f,
                        i % 2 == 0 ? 0.0f : 1.0f);
            post(i % 2 == 0 ? *p.blurB : *p.blurA,
                 i % 2 == 0 ? p.blurA->color.id : p.blurB->color.id, 1);
        }
    }
    Bind(1, GL_TEXTURE_2D, p.blurA->color.id);
    post(settings.fxaa ? *p.mapped : *p.output, postSource, 2);
    if (settings.fxaa)
        post(*p.output, p.mapped->color.id, 3);
    mark(7);
    if (timing) {
        timer.pending = true;
        timer.frame = p.frame;
    }
    CheckGL("3D frame");
    (void)vp;
    stats.frameIndex = p.frame;
    stats.gpuSampleFrameIndex = p.lastGPUFrame;
    stats.gpuMilliseconds = p.lastGPU;
    stats.gpuTimeAvailable = p.hasGPU;
    stats.passMilliseconds = p.lastPasses;
    stats.passTimesAvailable = p.hasGPU;
    stats.cpuMilliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return stats;
}
void Renderer3D::Present(int width, int height) {
    if (width <= 0 || height <= 0)
        return;
    State state;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_Impl->output->fbo.id);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, m_Impl->width, m_Impl->height, 0, 0, width, height, GL_COLOR_BUFFER_BIT,
                      GL_LINEAR);
    CheckGL("3D present");
}
std::vector<unsigned char> Renderer3D::ReadPixels() const {
    State state;
    const auto &p = *m_Impl;
    std::vector<unsigned char> out(static_cast<std::size_t>(p.width) *
                                   static_cast<std::size_t>(p.height) * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, p.output->fbo.id);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, p.width, p.height, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    CheckGL("3D readback");
    return out;
}
} // namespace Engine::Render3D
