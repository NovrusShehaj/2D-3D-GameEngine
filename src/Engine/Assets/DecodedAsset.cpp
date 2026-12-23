#include "DecodedAsset.hpp"
#include "../Audio/Miniaudio.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "StbImage.hpp"
#include <fstream>
#include <stdexcept>
#include <type_traits>
namespace Engine::Assets::Detail {
namespace {
std::pair<std::size_t, std::size_t> ModelBytes(const Render3D::ModelData &d) {
    std::size_t cpu = sizeof(d), gpu = 0;
    const auto vectorBytes = [](const auto &v) {
        return v.capacity() * sizeof(typename std::decay_t<decltype(v)>::value_type);
    };
    cpu += vectorBytes(d.meshes) + vectorBytes(d.images) + vectorBytes(d.materials) +
           vectorBytes(d.nodes) + vectorBytes(d.roots) + vectorBytes(d.rig.parents) +
           vectorBytes(d.rig.rest) + vectorBytes(d.rig.skins) + vectorBytes(d.clips);
    for (const auto &m : d.meshes) {
        cpu += vectorBytes(m.vertices) + vectorBytes(m.indices);
        gpu +=
            m.vertices.size() * sizeof(Render3D::Vertex) + m.indices.size() * sizeof(std::uint32_t);
    }
    for (const auto &i : d.images) {
        cpu += vectorBytes(i.rgba);
        gpu += i.rgba.size() * 3;
    }
    for (const auto &n : d.nodes)
        cpu += n.name.capacity() + 1 + vectorBytes(n.meshes);
    for (const auto &skin : d.rig.skins)
        cpu += skin.name.capacity() + 1 + vectorBytes(skin.joints) + vectorBytes(skin.inverseBind);
    for (const auto &clip : d.clips) {
        cpu += clip.name.capacity() + 1 + vectorBytes(clip.channels) + vectorBytes(clip.events);
        for (const auto &channel : clip.channels)
            cpu += vectorBytes(channel.times) + vectorBytes(channel.values);
        for (const auto &event : clip.events)
            cpu += event.name.capacity() + 1;
    }
    return {cpu, gpu};
}
} // namespace
DecodedAsset DecodeAsset(const std::filesystem::path &root, AssetKind kind,
                         const std::string &relative, std::size_t limit) {
    DecodedAsset out;
    out.kind = kind;
    AssetManager resolver(nullptr, root);
    std::filesystem::path path;
    if (!resolver.ResolvePath(relative, path)) {
        out.error = "path rejected";
        return out;
    }
    if (kind == AssetKind::Model) {
        out.model = std::make_unique<Render3D::ModelData>();
        if (!Render3D::GltfLoader::Load(resolver, relative, *out.model, out.error))
            return out;
        const auto sizes = ModelBytes(*out.model);
        out.cpuBytes = sizes.first;
        out.gpuBytes = sizes.second;
        if (out.cpuBytes > limit || out.gpuBytes > limit) {
            out.model.reset();
            out.error = "decoded model exceeds budget";
        }
        return out;
    }
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (!file || size < 0 || static_cast<std::uintmax_t>(size) > limit) {
        out.error = "asset read exceeds budget or file missing";
        return out;
    }
    out.text.resize(static_cast<std::size_t>(size));
    file.seekg(0);
    if (size > 0 && !file.read(out.text.data(), size)) {
        out.error = "asset read failed";
        return out;
    }
    if (kind == AssetKind::Texture) {
        if (!DecodeImage(reinterpret_cast<const unsigned char *>(out.text.data()), out.text.size(),
                         out.width, out.height, out.channels, out.bytes, out.error, limit))
            return out;
        out.text.clear();
        out.text.shrink_to_fit();
        out.cpuBytes = out.bytes.size();
        out.gpuBytes = out.bytes.size();
    } else if (kind == AssetKind::Json) {
        out.json = std::make_unique<JsonAsset>();
        if (!out.json->Parse(out.text, out.error, limit))
            return out;
        out.cpuBytes = out.json->GetMemoryBytes();
        out.text.clear();
        out.text.shrink_to_fit();
        if (out.cpuBytes > limit || out.gpuBytes > limit) {
            out.json.reset();
            out.error = "JSON retained payload exceeds budget";
        }
    } else if (kind == AssetKind::Audio) {
        ma_decoder decoder;
        auto config = ma_decoder_config_init(ma_format_f32, 2, 48000);
        if (ma_decoder_init_memory(out.text.data(), out.text.size(), &config, &decoder) !=
            MA_SUCCESS) {
            out.error = "invalid audio";
            return out;
        }
        float sample[2]{};
        ma_uint64 read = 0;
        auto result = ma_decoder_read_pcm_frames(&decoder, sample, 1, &read);
        ma_decoder_uninit(&decoder);
        if (result != MA_SUCCESS || read != 1) {
            out.error = "empty audio";
            return out;
        }
        out.bytes.assign(out.text.begin(), out.text.end());
        out.text.clear();
        out.text.shrink_to_fit();
        out.cpuBytes = out.bytes.size();
    } else
        out.cpuBytes = out.text.size();
    return out;
}
} // namespace Engine::Assets::Detail
