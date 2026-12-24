#include "../Assets/StbImage.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Render3D/Model.hpp"
#include "Validation.hpp"
#include "cgltf.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <set>
namespace Engine::Render3D {
namespace {
constexpr std::size_t Limit = 64u * 1024u * 1024u;
struct Context {
    Assets::AssetManager *assets;
    std::size_t used = 0;
};
struct alignas(std::max_align_t) Allocation {
    std::size_t size;
};
void *Allocate(void *user, cgltf_size size) {
    auto &c = *static_cast<Context *>(user);
    if (size > Limit * 4 - c.used)
        return nullptr;
    auto *h = static_cast<Allocation *>(std::malloc(sizeof(Allocation) + size));
    if (!h)
        return nullptr;
    h->size = size;
    c.used += size;
    return h + 1;
}
void Free(void *user, void *ptr) {
    if (!ptr)
        return;
    auto *h = static_cast<Allocation *>(ptr) - 1;
    static_cast<Context *>(user)->used -= h->size;
    std::free(h);
}
bool Read(Context &context, const std::filesystem::path &path, std::vector<unsigned char> &bytes) {
    const auto relative = path.lexically_relative(context.assets->GetRoot());
    std::filesystem::path resolved;
    if (!context.assets->ResolvePath(relative.generic_u8string(), resolved))
        return false;
    std::ifstream in(resolved, std::ios::binary | std::ios::ate);
    if (!in)
        return false;
    const auto size = in.tellg();
    if (size <= 0 || static_cast<std::uintmax_t>(size) > Limit)
        return false;
    bytes.resize(static_cast<std::size_t>(size));
    in.seekg(0);
    in.read(reinterpret_cast<char *>(bytes.data()), size);
    return static_cast<bool>(in);
}
cgltf_result ReadBuffer(const cgltf_memory_options *memory, const cgltf_file_options *file,
                        const char *path, cgltf_size *size, void **data) noexcept {
    try {

        auto &c = *static_cast<Context *>(file->user_data);
        std::vector<unsigned char> bytes;
        // cgltf joins the UTF-8 glTF path with the decoded URI; decode those
        // bytes as UTF-8 instead of the Windows ANSI code page.
        if (!Read(c, std::filesystem::u8path(path), bytes))
            return cgltf_result_io_error;
        if (*size > bytes.size())
            return cgltf_result_data_too_short;
        const auto n = *size ? *size : bytes.size();
        *data = memory->alloc_func(memory->user_data, n);
        if (!*data)
            return cgltf_result_out_of_memory;
        std::memcpy(*data, bytes.data(), n);
        *size = n;
        return cgltf_result_success;
    } catch (const std::bad_alloc &) {
        return cgltf_result_out_of_memory;
    } catch (...) {
        return cgltf_result_io_error;
    }
}
void ReleaseBuffer(const cgltf_memory_options *m, const cgltf_file_options *, void *data,
                   cgltf_size) {
    m->free_func(m->user_data, data);
}
void Require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
bool Range(std::size_t offset, std::size_t count, std::size_t stride, std::size_t element,
           std::size_t size) {
    return count > 0 && offset <= size && element <= size - offset && stride >= element &&
           (count - 1) <= (size - offset - element) / stride;
}
bool SparseIndexType(cgltf_component_type type) {
    return type == cgltf_component_type_r_8u || type == cgltf_component_type_r_16u ||
           type == cgltf_component_type_r_32u;
}
std::uint64_t ReadSparseIndex(const unsigned char *data, std::size_t size) {
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < size; ++i)
        value |= static_cast<std::uint64_t>(data[i]) << (i * 8);
    return value;
}
void CheckAccessor(const cgltf_accessor &a) {
    const auto component = cgltf_component_size(a.component_type),
               element = cgltf_calc_size(a.type, a.component_type);
    Require(component > 0 && element > 0 && a.count > 0 && a.count <= 2000000,
            "invalid/oversized accessor");
    if (a.buffer_view)
        Require(Range(a.offset, a.count, a.stride, element, a.buffer_view->size) &&
                    a.offset % component == 0 && a.buffer_view->offset % component == 0 &&
                    a.stride % component == 0,
                "invalid accessor bounds/alignment");
    if (a.is_sparse) {
        const auto &sp = a.sparse;
        const auto ic = cgltf_component_size(sp.indices_component_type);
        Require(sp.count <= a.count && sp.indices_buffer_view && sp.values_buffer_view &&
                    SparseIndexType(sp.indices_component_type) && ic > 0,
                "invalid sparse accessor");
        Require(Range(sp.indices_byte_offset, sp.count, ic, ic, sp.indices_buffer_view->size) &&
                    Range(sp.values_byte_offset, sp.count, element, element,
                          sp.values_buffer_view->size),
                "invalid sparse range");
        Require((sp.indices_buffer_view->offset + sp.indices_byte_offset) % ic == 0 &&
                    (sp.values_buffer_view->offset + sp.values_byte_offset) % component == 0,
                "invalid sparse alignment");
        // cgltf_accessor_unpack_floats() trusts sparse index values and writes
        // at element offsets without checking them; validate every index here
        // before any unpack (glTF requires strictly increasing indices).
        const auto *view_data = cgltf_buffer_view_data(sp.indices_buffer_view);
        Require(view_data != nullptr, "invalid sparse indices");
        const auto *index_data = view_data + sp.indices_byte_offset;
        std::uint64_t previous = 0;
        bool have_previous = false;
        for (std::size_t i = 0; i < static_cast<std::size_t>(sp.count); ++i) {
            const auto index = ReadSparseIndex(index_data + i * static_cast<std::size_t>(ic),
                                               static_cast<std::size_t>(ic));
            Require(index < a.count, "sparse index out of bounds");
            Require(!have_previous || index > previous,
                    "sparse indices must be strictly increasing");
            previous = index;
            have_previous = true;
        }
    }
}
std::vector<float> Unpack(const cgltf_accessor &a) {
    CheckAccessor(a);
    const auto n = cgltf_num_components(a.type);
    std::vector<float> values(a.count * n);
    Require(cgltf_accessor_unpack_floats(&a, values.data(), values.size()) == values.size(),
            "accessor decode failed");
    for (float f : values)
        Require(std::isfinite(f), "nonfinite vertex");
    return values;
}
std::vector<unsigned char> Base64(const std::string &uri) {
    const auto comma = uri.find(',');
    Require(comma != std::string::npos && uri.substr(0, comma).find(";base64") != std::string::npos,
            "unsupported data URI");
    std::vector<unsigned char> out;
    std::uint32_t bits = 0;
    int count = 0;
    bool padding = false;
    const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (std::size_t i = comma + 1; i < uri.size(); ++i) {
        if (uri[i] == '=') {
            padding = true;
            continue;
        }
        Require(!padding, "invalid base64 padding");
        auto v = alphabet.find(uri[i]);
        Require(v != std::string::npos, "invalid base64");
        bits = (bits << 6) | static_cast<std::uint32_t>(v);
        count += 6;
        if (count >= 8) {
            count -= 8;
            out.push_back(static_cast<unsigned char>(bits >> count));
            Require(out.size() <= Limit, "oversized image");
        }
    }
    return out;
}
TextureView Texture(const cgltf_texture_view &view, const cgltf_data &data) {
    TextureView t;
    if (!view.texture)
        return t;
    Require(view.texture->image != nullptr && !view.texture->has_basisu && !view.texture->has_webp,
            "unsupported texture extension");
    t.image = static_cast<int>(view.texture->image - data.images);
    t.texCoord = view.texcoord;
    if (view.has_transform) {
        t.offset = {view.transform.offset[0], view.transform.offset[1]};
        t.scale = {view.transform.scale[0], view.transform.scale[1]};
        t.rotation = view.transform.rotation;
        if (view.transform.has_texcoord)
            t.texCoord = view.transform.texcoord;
    }
    Require(t.texCoord >= 0 && t.texCoord <= 1, "only UV0/UV1 are supported");
    if (view.texture->sampler) {
        auto &sam = *view.texture->sampler;
        t.wrapS = static_cast<int>(sam.wrap_s);
        t.wrapT = static_cast<int>(sam.wrap_t);
        if (sam.min_filter)
            t.minFilter = static_cast<int>(sam.min_filter);
        if (sam.mag_filter)
            t.magFilter = static_cast<int>(sam.mag_filter);
    }
    return t;
}
} // namespace
Mat4 ModelData::WorldTransform(std::size_t node) const {
    if (node >= nodes.size())
        throw std::out_of_range("model node");
    Mat4 world = nodes[node].local;
    std::size_t visits = 0;
    for (int p = nodes[node].parent; p >= 0; p = nodes[static_cast<std::size_t>(p)].parent) {
        if (static_cast<std::size_t>(p) >= nodes.size() || ++visits > nodes.size())
            throw std::logic_error("model hierarchy cycle");
        world = nodes[static_cast<std::size_t>(p)].local * world;
    }
    return world;
}
bool GltfLoader::Load(Assets::AssetManager &assets, const std::string &relative, ModelData &output,
                      std::string &error) {
    try {
        Context context{&assets};
        std::filesystem::path path;
        Require(assets.ResolvePath(relative, path), "model path rejected");
        std::vector<unsigned char> bytes;
        Require(Read(context, path, bytes), "cannot read model");
        cgltf_options options{};
        options.memory = {Allocate, Free, &context};
        options.file = {ReadBuffer, ReleaseBuffer, &context};
        cgltf_data *raw = nullptr;
        Require(cgltf_parse(&options, bytes.data(), bytes.size(), &raw) == cgltf_result_success,
                "invalid glTF/GLB");
        std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
        Require(data->nodes_count <= 10000 && data->meshes_count <= 10000 &&
                    data->images_count <= 256,
                "model exceeds limits");
        for (std::size_t i = 0; i < data->extensions_required_count; ++i) {
            const std::string ext = data->extensions_required[i];
            Require(ext == "KHR_texture_transform" || ext == "KHR_materials_unlit" ||
                        ext == "KHR_materials_emissive_strength",
                    "unsupported required glTF extension");
        }
        for (std::size_t i = 0; i < data->buffers_count; ++i)
            Require(data->buffers[i].size <= Limit, "oversized buffer");
        // Keep the base path UTF-8: path.string() narrows to the ANSI code page
        // on Windows and breaks external buffers under non-ASCII asset roots.
        const std::string utf8Path = path.generic_u8string();
        Require(cgltf_load_buffers(&options, data.get(), utf8Path.c_str()) == cgltf_result_success,
                "cannot load bounded model buffers");
        for (std::size_t i = 0; i < data->buffer_views_count; ++i) {
            auto &v = data->buffer_views[i];
            Require(v.buffer && !v.has_meshopt_compression && v.offset <= v.buffer->size &&
                        v.size <= v.buffer->size - v.offset,
                    "invalid buffer view");
        }
        for (std::size_t i = 0; i < data->accessors_count; ++i)
            CheckAccessor(data->accessors[i]);
        // Parent walking is bounded before cgltf's recursive node helpers/validation.
        for (std::size_t i = 0; i < data->nodes_count; ++i) {
            auto *n = &data->nodes[i];
            std::set<cgltf_node *> visited;
            while (n) {
                Require(visited.insert(n).second && visited.size() <= 256,
                        "node cycle/depth limit");
                n = n->parent;
            }
        }
        Require(cgltf_validate(data.get()) == cgltf_result_success, "invalid glTF structure");
        ModelData model;
        std::size_t decodedBytes = 0;
        for (std::size_t i = 0; i < data->images_count; ++i) {
            const auto &image = data->images[i];
            std::vector<unsigned char> encoded;
            if (image.buffer_view) {
                auto &v = *image.buffer_view;
                const auto *start = static_cast<const unsigned char *>(v.buffer->data) + v.offset;
                encoded.assign(start, start + v.size);
            } else if (image.uri) {
                std::string uri = image.uri;
                if (uri.rfind("data:", 0) == 0)
                    encoded = Base64(uri);
                else {
                    cgltf_decode_uri(uri.data());
                    Require(uri.find(':') == std::string::npos &&
                                Read(context, path.parent_path() / std::filesystem::u8path(uri),
                                     encoded),
                            "texture path rejected/missing");
                }
            } else
                Require(false, "missing image source");
            Image decoded;
            int channels = 0;
            std::string cause;
            Require(Assets::Detail::DecodeImage(encoded.data(), encoded.size(), decoded.width,
                                                decoded.height, channels, decoded.rgba, cause),
                    "invalid model image");
            // The shared 2D decoder flips rows for bottom-left sprite UVs.
            // glTF's UV origin is top-left; restore source row order here.
            const std::size_t row = static_cast<std::size_t>(decoded.width) * 4;
            for (int y = 0; y < decoded.height / 2; ++y)
                for (std::size_t x = 0; x < row; ++x)
                    std::swap(
                        decoded.rgba[static_cast<std::size_t>(y) * row + x],
                        decoded.rgba[static_cast<std::size_t>(decoded.height - 1 - y) * row + x]);
            Require(decoded.rgba.size() <= Limit * 2 - decodedBytes, "model image budget exceeded");
            decodedBytes += decoded.rgba.size();
            model.images.push_back(std::move(decoded));
        }
        for (std::size_t i = 0; i < data->materials_count; ++i) {
            auto &src = data->materials[i];
            Material m;
            auto &p = src.pbr_metallic_roughness;
            m.baseColor = {p.base_color_factor[0], p.base_color_factor[1], p.base_color_factor[2],
                           p.base_color_factor[3]};
            m.metallic = p.metallic_factor;
            m.roughness = p.roughness_factor;
            m.emissive = {src.emissive_factor[0], src.emissive_factor[1], src.emissive_factor[2]};
            if (src.has_emissive_strength)
                m.emissive = m.emissive * src.emissive_strength.emissive_strength;
            m.doubleSided = src.double_sided != 0;
            m.unlit = src.unlit != 0;
            m.alphaMode = static_cast<AlphaMode>(src.alpha_mode);
            m.alphaCutoff = src.alpha_cutoff;
            m.normalScale = src.normal_texture.scale;
            m.occlusionStrength = src.occlusion_texture.scale;
            m.textures = {
                {Texture(p.base_color_texture, *data), Texture(p.metallic_roughness_texture, *data),
                 Texture(src.normal_texture, *data), Texture(src.occlusion_texture, *data),
                 Texture(src.emissive_texture, *data)}};
            Detail::ValidateMaterial(m);
            model.materials.push_back(m);
        }
        model.materials.push_back(Material{});
        std::vector<std::vector<std::size_t>> meshMap(data->meshes_count);
        std::size_t totalVertices = 0, totalIndices = 0;
        for (std::size_t mi = 0; mi < data->meshes_count; ++mi)
            for (std::size_t pi = 0; pi < data->meshes[mi].primitives_count; ++pi) {
                auto &p = data->meshes[mi].primitives[pi];
                Require(!p.has_draco_mesh_compression && p.targets_count == 0,
                        "compressed/morph meshes are not supported");
                Require(p.type == cgltf_primitive_type_triangles ||
                            p.type == cgltf_primitive_type_triangle_strip ||
                            p.type == cgltf_primitive_type_triangle_fan,
                        "non-triangle primitive");
                const auto *position = cgltf_find_accessor(&p, cgltf_attribute_type_position, 0);
                Require(position && position->type == cgltf_type_vec3, "missing positions");
                MeshData mesh;
                totalVertices += position->count;
                Require(totalVertices <= 2000000, "model vertex limit");
                mesh.vertices.resize(position->count);
                bool hasNormals = false;
                for (std::size_t ai = 0; ai < p.attributes_count; ++ai) {
                    auto &attr = p.attributes[ai];
                    if (attr.type != cgltf_attribute_type_position &&
                        attr.type != cgltf_attribute_type_normal &&
                        attr.type != cgltf_attribute_type_texcoord &&
                        attr.type != cgltf_attribute_type_color &&
                        attr.type != cgltf_attribute_type_joints &&
                        attr.type != cgltf_attribute_type_weights)
                        continue;
                    Require(attr.data->count == position->count, "attribute count mismatch");
                    if (attr.type == cgltf_attribute_type_joints ||
                        attr.type == cgltf_attribute_type_weights)
                        Require(attr.index == 0 && attr.data->type == cgltf_type_vec4,
                                "only four skin influences supported");
                    if (attr.type == cgltf_attribute_type_joints)
                        Require(!attr.data->normalized &&
                                    (attr.data->component_type == cgltf_component_type_r_8u ||
                                     attr.data->component_type == cgltf_component_type_r_16u),
                                "invalid joints accessor");
                    const auto values = Unpack(*attr.data);
                    const auto components = cgltf_num_components(attr.data->type);
                    for (std::size_t vi = 0; vi < mesh.vertices.size(); ++vi) {
                        auto &v = mesh.vertices[vi];
                        const auto *f = values.data() + vi * components;
                        if (attr.type == cgltf_attribute_type_position) {
                            Require(components == 3, "position shape");
                            v.position = {f[0], f[1], f[2]};
                            mesh.bounds.Include(v.position);
                        }
                        if (attr.type == cgltf_attribute_type_normal) {
                            Require(components == 3, "normal shape");
                            v.normal = Normalize({f[0], f[1], f[2]});
                            hasNormals = true;
                        }
                        if (attr.type == cgltf_attribute_type_texcoord) {
                            Require(components == 2, "UV shape");
                            if (attr.index == 0)
                                v.uv = {f[0], f[1]};
                            if (attr.index == 1)
                                v.uv1 = {f[0], f[1]};
                        }
                        if (attr.type == cgltf_attribute_type_joints)
                            for (std::size_t j = 0; j < 4; ++j) {
                                Require(f[j] >= 0 && f[j] < 128 && std::floor(f[j]) == f[j],
                                        "joint index exceeds limit");
                                v.joints[j] = static_cast<std::uint16_t>(f[j]);
                            }
                        if (attr.type == cgltf_attribute_type_weights) {
                            float sum = 0;
                            for (std::size_t j = 0; j < 4; ++j) {
                                Require(f[j] >= 0, "negative skin weight");
                                sum += f[j];
                            }
                            Require(sum > 1e-8f, "empty skin weights");
                            for (std::size_t j = 0; j < 4; ++j)
                                v.weights[j] = f[j] / sum;
                        }
                        if (attr.type == cgltf_attribute_type_color) {
                            Require(components == 3 || components == 4, "colour shape");
                            std::copy(f, f + components, v.color);
                        }
                    }
                }
                Require((cgltf_find_accessor(&p, cgltf_attribute_type_joints, 0) != nullptr) ==
                            (cgltf_find_accessor(&p, cgltf_attribute_type_weights, 0) != nullptr),
                        "skin joints/weights must be paired");
                std::vector<std::uint32_t> indices;
                if (p.indices) {
                    Require(p.indices->type == cgltf_type_scalar && !p.indices->normalized &&
                                (p.indices->component_type == cgltf_component_type_r_8u ||
                                 p.indices->component_type == cgltf_component_type_r_16u ||
                                 p.indices->component_type == cgltf_component_type_r_32u),
                            "invalid index accessor");
                    const auto sparseIndices =
                        p.indices->is_sparse ? Unpack(*p.indices) : std::vector<float>{};
                    for (std::size_t i = 0; i < p.indices->count; ++i) {
                        const auto index = p.indices->is_sparse
                                               ? static_cast<std::size_t>(sparseIndices[i])
                                               : cgltf_accessor_read_index(p.indices, i);
                        Require(index < mesh.vertices.size(), "index out of bounds");
                        indices.push_back(static_cast<std::uint32_t>(index));
                    }
                } else
                    for (std::size_t i = 0; i < mesh.vertices.size(); ++i)
                        indices.push_back(static_cast<std::uint32_t>(i));
                if (p.type == cgltf_primitive_type_triangles) {
                    Require(indices.size() % 3 == 0, "incomplete triangles");
                    mesh.indices = std::move(indices);
                } else
                    for (std::size_t i = 2; i < indices.size(); ++i) {
                        if (p.type == cgltf_primitive_type_triangle_fan)
                            mesh.indices.insert(mesh.indices.end(),
                                                {indices[0], indices[i - 1], indices[i]});
                        else if (i % 2 == 0)
                            mesh.indices.insert(mesh.indices.end(),
                                                {indices[i - 2], indices[i - 1], indices[i]});
                        else
                            mesh.indices.insert(mesh.indices.end(),
                                                {indices[i - 1], indices[i - 2], indices[i]});
                    }
                Require(mesh.indices.size() <= 6000000 - totalIndices,
                        "model index budget exceeded");
                totalIndices += mesh.indices.size();
                if (!hasNormals) {
                    for (auto &v : mesh.vertices)
                        v.normal = {};
                    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
                        auto &a = mesh.vertices[mesh.indices[i]],
                             &b = mesh.vertices[mesh.indices[i + 1]],
                             &c = mesh.vertices[mesh.indices[i + 2]];
                        const auto n = Cross(b.position - a.position, c.position - a.position);
                        a.normal += n;
                        b.normal += n;
                        c.normal += n;
                    }
                    for (auto &v : mesh.vertices)
                        v.normal = Length(v.normal) > 1e-8f ? Normalize(v.normal) : Vec3{0, 1, 0};
                }
                mesh.material = p.material ? static_cast<std::size_t>(p.material - data->materials)
                                           : model.materials.size() - 1;
                meshMap[mi].push_back(model.meshes.size());
                model.meshes.push_back(std::move(mesh));
            }
        model.nodes.resize(data->nodes_count);
        for (std::size_t i = 0; i < data->nodes_count; ++i) {
            auto &src = data->nodes[i];
            auto &node = model.nodes[i];
            node.skin = src.skin ? static_cast<int>(src.skin - data->skins) : -1;
            if (src.name)
                node.name = src.name;
            cgltf_node_transform_local(&src, node.local.m);
            for (float v : node.local.m)
                Require(std::isfinite(v), "nonfinite node transform");
            (void)Inverse(node.local);
            node.parent = src.parent ? static_cast<int>(src.parent - data->nodes) : -1;
            if (src.mesh)
                node.meshes = meshMap[static_cast<std::size_t>(src.mesh - data->meshes)];
        }
        if (data->scene)
            for (std::size_t i = 0; i < data->scene->nodes_count; ++i)
                model.roots.push_back(
                    static_cast<std::size_t>(data->scene->nodes[i] - data->nodes));
        else
            for (std::size_t i = 0; i < model.nodes.size(); ++i)
                if (model.nodes[i].parent < 0)
                    model.roots.push_back(i);
        model.rig.parents.reserve(model.nodes.size());
        model.rig.rest.reserve(model.nodes.size());
        for (std::size_t i = 0; i < model.nodes.size(); ++i) {
            const auto &n = data->nodes[i];
            Animation::LocalTransform local;
            local.translation = {n.translation[0], n.translation[1], n.translation[2]};
            local.rotation = {n.rotation[0], n.rotation[1], n.rotation[2], n.rotation[3]};
            local.scale = {n.scale[0], n.scale[1], n.scale[2]};
            local.usesMatrix = n.has_matrix != 0;
            local.matrix = model.nodes[i].local;
            model.rig.parents.push_back(model.nodes[i].parent);
            model.rig.rest.push_back(local);
        }
        Require(data->skins_count <= 256 && data->animations_count <= 256, "skin/clip limit");
        for (std::size_t si = 0; si < data->skins_count; ++si) {
            const auto &src = data->skins[si];
            Animation::Skin skin;
            if (src.name)
                skin.name = src.name;
            Require(src.joints_count > 0 && src.joints_count <= 128, "skin joint limit");
            for (std::size_t j = 0; j < src.joints_count; ++j)
                skin.joints.push_back(static_cast<std::size_t>(src.joints[j] - data->nodes));
            skin.inverseBind.resize(src.joints_count);
            if (src.inverse_bind_matrices) {
                Require(src.inverse_bind_matrices->type == cgltf_type_mat4 &&
                            src.inverse_bind_matrices->component_type ==
                                cgltf_component_type_r_32f &&
                            src.inverse_bind_matrices->count == src.joints_count,
                        "inverse bind shape");
                const auto values = Unpack(*src.inverse_bind_matrices);
                for (std::size_t j = 0; j < src.joints_count; ++j)
                    std::copy(values.begin() + static_cast<std::ptrdiff_t>(j * 16),
                              values.begin() + static_cast<std::ptrdiff_t>((j + 1) * 16),
                              skin.inverseBind[j].m);
            }
            model.rig.skins.push_back(std::move(skin));
        }
        Animation::ValidateRig(model.rig);
        for (const auto &node : model.nodes)
            if (node.skin >= 0) {
                Require(static_cast<std::size_t>(node.skin) < model.rig.skins.size(),
                        "invalid node skin");
                for (auto mesh : node.meshes)
                    for (const auto &vertex : model.meshes[mesh].vertices) {
                        float sum = 0;
                        for (std::size_t j = 0; j < 4; ++j) {
                            sum += vertex.weights[j];
                            if (vertex.weights[j] > 0)
                                Require(vertex.joints[j] <
                                            model.rig.skins[static_cast<std::size_t>(node.skin)]
                                                .joints.size(),
                                        "skin index out of range");
                        }
                        Require(sum > .999f && sum < 1.001f, "missing skin weights");
                    }
            }
        std::size_t animationValues = 0;
        for (std::size_t ai = 0; ai < data->animations_count; ++ai) {
            const auto &src = data->animations[ai];
            Animation::Clip clip;
            clip.name = src.name ? src.name : std::to_string(ai);
            Require(src.channels_count <= 10000, "channel limit");
            for (std::size_t ci = 0; ci < src.channels_count; ++ci) {
                const auto &channel = src.channels[ci];
                Require(channel.target_node && channel.sampler, "invalid animation channel");
                const auto &sampler = *channel.sampler;
                Require(sampler.input && sampler.output &&
                            sampler.input->type == cgltf_type_scalar &&
                            sampler.input->component_type == cgltf_component_type_r_32f &&
                            sampler.output->component_type == cgltf_component_type_r_32f,
                        "invalid animation sampler");
                Animation::Channel c;
                c.node = static_cast<std::size_t>(channel.target_node - data->nodes);
                if (channel.target_path == cgltf_animation_path_type_translation)
                    c.path = Animation::ChannelPath::Translation;
                else if (channel.target_path == cgltf_animation_path_type_rotation)
                    c.path = Animation::ChannelPath::Rotation;
                else if (channel.target_path == cgltf_animation_path_type_scale)
                    c.path = Animation::ChannelPath::Scale;
                else
                    Require(false, "morph animation is unsupported");
                const std::size_t components = c.path == Animation::ChannelPath::Rotation ? 4 : 3;
                Require(cgltf_num_components(sampler.output->type) == components,
                        "animation output shape");
                c.interpolation =
                    sampler.interpolation == cgltf_interpolation_type_step
                        ? Animation::Interpolation::Step
                        : (sampler.interpolation == cgltf_interpolation_type_cubic_spline
                               ? Animation::Interpolation::CubicSpline
                               : Animation::Interpolation::Linear);
                c.times = Unpack(*sampler.input);
                const auto values = Unpack(*sampler.output);
                Require(values.size() <= 8000000 - animationValues, "animation output budget");
                animationValues += values.size();
                for (std::size_t k = 0; k < sampler.output->count; ++k) {
                    Animation::KeyValue value{};
                    std::copy_n(values.data() + k * components, components, value.data());
                    c.values.push_back(value);
                }
                for (float t : c.times)
                    clip.duration = std::max(clip.duration, t);
                clip.channels.push_back(std::move(c));
            }
            Animation::ValidateClip(model.rig, clip);
            model.clips.push_back(std::move(clip));
        }
        Require(!model.meshes.empty(), "model contains no meshes");
        output = std::move(model);
        error.clear();
        return true;
    } catch (const std::exception &e) {
        error = e.what();
        return false;
    }
}
} // namespace Engine::Render3D
