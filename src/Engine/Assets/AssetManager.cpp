// AssetManager.cpp
// P07: root/path resolution, cache, loaders, placeholders, and lifetime.
#include "Engine/Assets/AssetManager.hpp"
#include "DecodedAsset.hpp"
#include "Engine/Render3D/Renderer3D.hpp"

#include "../Audio/Miniaudio.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "JsonParser.hpp"
#include "StbImage.hpp"

#include <atomic>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <limits.h>
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Engine::Assets {
namespace {

constexpr std::uintmax_t kMaxAssetBytes = 64u * 1024u * 1024u;

std::filesystem::path AbsoluteNoThrow(const std::filesystem::path &path) {
    std::error_code error;
    const std::filesystem::path absolute = std::filesystem::absolute(path, error);
    return error ? path : absolute;
}

std::filesystem::path ExecutableDirectory() {
#if defined(__linux__)
    std::error_code error;
    const std::filesystem::path executable = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) {
        return executable.parent_path();
    }
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    if (size > 0) {
        std::string buffer(size, '\0');
        if (_NSGetExecutablePath(buffer.data(), &size) == 0) {
            std::error_code error;
            const std::filesystem::path executable =
                std::filesystem::weakly_canonical(buffer.c_str(), error);
            return error ? std::filesystem::path(buffer.c_str()).parent_path()
                         : executable.parent_path();
        }
    }
#elif defined(_WIN32)
    std::vector<wchar_t> buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            break;
        }
        if (length < buffer.size() - 1) {
            return std::filesystem::path(buffer.data()).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
#endif
    return {};
}

bool IsDirectory(const std::filesystem::path &path) {
    std::error_code error;
    return std::filesystem::is_directory(path, error) && !error;
}

bool ReadFile(const std::filesystem::path &path, std::string &contents, std::string &error,
              std::uint64_t &reads) {
    ++reads;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "cannot open file";
        return false;
    }
    input.seekg(0, std::ios::end);
    const std::streamoff size = input.tellg();
    if (size < 0 || static_cast<std::uintmax_t>(size) > kMaxAssetBytes) {
        error = "file is empty or exceeds the asset size limit";
        return false;
    }
    input.seekg(0, std::ios::beg);
    contents.resize(static_cast<std::size_t>(size));
    if (size > 0) {
        input.read(contents.data(), size);
        if (!input) {
            error = "file read failed";
            contents.clear();
            return false;
        }
    }
    return true;
}

std::string TypeKey(std::type_index type) { return std::string(type.name()); }

constexpr std::uint32_t kMaxSlotGeneration = 0xFFFFFFFFu;
constexpr std::size_t kMaxSlots = 0xFFFFFFFEu; // handle indices are 1-based 32-bit

std::uint32_t NextOwnerId() noexcept {
    static std::atomic<std::uint32_t> counter{0};
    std::uint32_t id = counter.fetch_add(1, std::memory_order_relaxed) + 1u;
    if (id == 0) {
        id = counter.fetch_add(1, std::memory_order_relaxed) + 1u;
    }
    return id;
}

} // namespace

struct AssetManager::Impl {
    struct Slot {
        std::uint32_t generation = 1;
        bool used = false;
        bool retired = false; // generation exhausted; never reused
        std::type_index type = std::type_index(typeid(void));
        std::string key;
        std::string relativePath;
        std::uint32_t references = 0;
        std::shared_ptr<void> asset;
    };

    Render::RenderDevice *renderer = nullptr;
    std::optional<Manifest> manifest;
    std::uint64_t manifestRevision = 0;
    std::filesystem::path root;
    Render::TextureFilter textureFilter = Render::TextureFilter::Linear;
    std::vector<Slot> slots;
    std::unordered_map<std::string, std::size_t> byKey;
    std::uint32_t owner = NextOwnerId();
    std::uint64_t sourceReads = 0;
};

AssetManager::AssetManager(Render::RenderDevice *renderer, std::filesystem::path root)
    : m_Impl(std::make_unique<Impl>()) {
    m_Impl->renderer = renderer;
    if (root.empty()) {
        root = ResolveRoot();
    }
    std::error_code error;
    const std::filesystem::path canonical = std::filesystem::weakly_canonical(root, error);
    m_Impl->root = error ? AbsoluteNoThrow(root) : canonical;
    if (!IsDirectory(m_Impl->root)) {
        Log::Warning("[assets] asset root does not exist: ", m_Impl->root.u8string());
    }
}

AssetManager::~AssetManager() { Shutdown(); }

const std::filesystem::path &AssetManager::GetRoot() const noexcept { return m_Impl->root; }

std::uint64_t AssetManager::ManifestRevision() const noexcept { return m_Impl->manifestRevision; }

bool AssetManager::ConfigureManifest(const std::filesystem::path &manifestFile,
                                     const std::filesystem::path &productRoot, bool shipping,
                                     const std::filesystem::path &developmentOverride,
                                     std::string &error) {
    if (shipping && !developmentOverride.empty()) {
        error = "shipping mode forbids development root override";
        return false;
    }
    Manifest next;
    if (!Manifest::Load(manifestFile,
                        developmentOverride.empty() ? productRoot : developmentOverride, next,
                        error))
        return false;
    auto &p = *m_Impl;
    std::set<std::string> changed, paths;
    if (p.manifest && p.root == next.Root()) {
        for (const auto &entry : p.manifest->Entries()) {
            auto other = next.Find(entry.id);
            if (!other || other->path != entry.path || other->sha256 != entry.sha256 ||
                other->required != entry.required || other->dependencies != entry.dependencies)
                changed.insert(entry.id);
        }
        for (const auto &entry : next.Entries())
            if (!p.manifest->Find(entry.id))
                changed.insert(entry.id);
        std::vector<std::string> order;
        if (!next.DependencyOrder(order, error))
            return false;
        for (const auto &id : order)
            for (const auto &dep : next.Find(id)->dependencies)
                if (changed.count(dep))
                    changed.insert(id);
        for (const auto &id : changed) {
            if (auto old = p.manifest->Find(id))
                paths.insert(CacheKey(old->path));
            if (auto newer = next.Find(id))
                paths.insert(CacheKey(newer->path));
        }
        for (std::size_t i = 0; i < p.slots.size(); ++i)
            if (p.slots[i].used && paths.count(CacheKey(p.slots[i].relativePath)))
                DestroySlot(i);
    } else {
        Shutdown();
    }
    p.root = next.Root();
    p.manifest = std::move(next);
    ++p.manifestRevision;
    return true;
}

bool AssetManager::ResolveManifestId(std::string_view id, std::string &path,
                                     std::string &error) const {
    path.clear();
    if (!m_Impl->manifest) {
        error = "manifest not configured";
        return false;
    }
    const auto &manifest = *m_Impl->manifest;
    auto entry = manifest.Find(id);
    if (!entry) {
        error = "unknown asset ID";
        return false;
    }
    std::set<std::string> verified;
    std::vector<std::string> pending{entry->id};
    while (!pending.empty()) {
        auto current = std::move(pending.back());
        pending.pop_back();
        if (!verified.insert(current).second)
            continue;
        std::filesystem::path resolved;
        if (!manifest.Resolve(current, resolved, error))
            return false;
        const auto *dep = manifest.Find(current);
        pending.insert(pending.end(), dep->dependencies.begin(), dep->dependencies.end());
    }
    path = entry->path;
    return true;
}

void AssetManager::SetTextureFilter(Render::TextureFilter filter) noexcept {
    m_Impl->textureFilter = filter;
}

Render::TextureFilter AssetManager::GetTextureFilter() const noexcept {
    return m_Impl->textureFilter;
}

std::filesystem::path AssetManager::ResolveRoot() {
    // P01-T01: on Windows, read the wide variable. The narrow copy is in the ANSI
    // code page, which replaces characters outside it with '?'.
#if defined(_WIN32)
    const wchar_t *environment = _wgetenv(L"ENGINE_ASSET_ROOT");
    const bool configuredRoot = environment != nullptr && environment[0] != L'\0';
#else
    const char *environment = std::getenv("ENGINE_ASSET_ROOT");
    const bool configuredRoot = environment != nullptr && environment[0] != '\0';
#endif
    if (configuredRoot) {
        const std::filesystem::path configured = AbsoluteNoThrow(environment);
        if (IsDirectory(configured)) {
            return configured;
        }
        Log::Warning("[assets] ENGINE_ASSET_ROOT is not a directory: ", configured.u8string());
    }

    // A packaged game reads content next to its executable regardless of the
    // working directory; prefer those locations before a ./assets tree so an
    // unrelated directory cannot shadow the packaged content.
    const std::filesystem::path executable = ExecutableDirectory();
    if (!executable.empty()) {
        const std::filesystem::path beside = executable / "assets";
        if (IsDirectory(beside)) {
            return beside;
        }
        const std::filesystem::path packaged =
            executable.parent_path() / "share" / "GameEngine" / "assets";
        if (IsDirectory(packaged)) {
            return packaged;
        }
    }

    std::error_code error;
    const std::filesystem::path working = std::filesystem::current_path(error);
    if (!error) {
        const std::filesystem::path development = working / "assets";
        if (IsDirectory(development)) {
            return development;
        }
    }

    return error ? std::filesystem::path("assets") : working / "assets";
}

bool AssetManager::ResolvePath(std::string_view relativePath,
                               std::filesystem::path &resolved) const {
    if (relativePath.empty() || relativePath.find('\0') != std::string_view::npos) {
        return false;
    }

    // P01-T01: relative asset paths are UTF-8 (they come from JSON and source), so
    // decode them as UTF-8, not in the Windows ANSI code page. On Windows, invalid
    // UTF-8 is rejected like any other malformed path.
    std::filesystem::path relative;
    try {
        relative = std::filesystem::u8path(std::string(relativePath));
    } catch (const std::system_error &) {
        return false;
    }
    if (relative.is_absolute() || relative.has_root_name() || relative.has_root_directory()) {
        return false;
    }
    for (const std::filesystem::path &component : relative) {
        if (component == "..") {
            return false;
        }
    }
    if (relative == "." || relative.filename().empty()) {
        return false;
    }

    std::error_code error;
    const std::filesystem::path canonicalRoot =
        std::filesystem::weakly_canonical(m_Impl->root, error);
    if (error) {
        return false;
    }
    const std::filesystem::path candidate =
        std::filesystem::weakly_canonical(canonicalRoot / relative, error);
    if (error) {
        return false;
    }
    const std::filesystem::path relativeToRoot = candidate.lexically_relative(canonicalRoot);
    if (relativeToRoot.empty() || relativeToRoot == ".") {
        return false;
    }
    for (const std::filesystem::path &component : relativeToRoot) {
        if (component == "..") {
            return false;
        }
    }
    resolved = candidate;
    return true;
}

std::string AssetManager::CacheKey(std::string_view relativePath) const {
    std::filesystem::path resolved;
    if (ResolvePath(relativePath, resolved)) {
        const std::filesystem::path relative = resolved.lexically_relative(m_Impl->root);
        if (!relative.empty()) {
            return relative.generic_u8string();
        }
    }
    return std::string(relativePath);
}

AssetManager::RawHandle AssetManager::InsertAsset(std::string_view relativePath,
                                                  std::type_index type,
                                                  std::shared_ptr<void> asset) {
    const std::string key = TypeKey(type) + "|" + CacheKey(relativePath);
    const auto existing = m_Impl->byKey.find(key);
    if (existing != m_Impl->byKey.end()) {
        Impl::Slot &slot = m_Impl->slots[existing->second];
        if (slot.references == std::numeric_limits<std::uint32_t>::max()) {
            throw std::overflow_error("asset reference count limit reached");
        }
        ++slot.references;
        return {static_cast<std::uint32_t>(existing->second + 1), slot.generation};
    }

    std::size_t index = m_Impl->slots.size();
    for (std::size_t i = 0; i < m_Impl->slots.size(); ++i) {
        if (!m_Impl->slots[i].used && !m_Impl->slots[i].retired) {
            index = i;
            break;
        }
    }
    if (index == m_Impl->slots.size()) {
        if (m_Impl->slots.size() >= kMaxSlots) {
            throw std::length_error("asset slot limit reached");
        }
        m_Impl->slots.emplace_back();
    }
    // Reserve the key map entry first so a failure cannot leave a used slot
    // that the cache does not know about.
    m_Impl->byKey.reserve(m_Impl->byKey.size() + 1);

    Impl::Slot &slot = m_Impl->slots[index];
    slot.used = true;
    slot.type = type;
    slot.key = key;
    slot.relativePath = std::string(relativePath);
    slot.references = 1;
    slot.asset = std::move(asset);
    m_Impl->byKey[key] = index;
    return {static_cast<std::uint32_t>(index + 1), slot.generation};
}

void AssetManager::DestroySlot(std::size_t index) noexcept {
    if (index >= m_Impl->slots.size()) {
        return;
    }
    Impl::Slot &slot = m_Impl->slots[index];
    if (!slot.used) {
        return;
    }
    m_Impl->byKey.erase(slot.key);
    slot.asset.reset();
    slot.used = false;
    slot.type = std::type_index(typeid(void));
    slot.key.clear();
    slot.relativePath.clear();
    slot.references = 0;
    if (slot.generation == kMaxSlotGeneration) {
        slot.retired = true; // never reissue a generation an old handle may hold
    } else {
        ++slot.generation;
    }
}

void *AssetManager::GetRaw(std::uint32_t index, std::uint32_t generation,
                           std::type_index type) noexcept {
    if (index == 0 || index > m_Impl->slots.size()) {
        return nullptr;
    }
    Impl::Slot &slot = m_Impl->slots[index - 1];
    if (!slot.used || slot.generation != generation || slot.type != type) {
        return nullptr;
    }
    return slot.asset.get();
}

const void *AssetManager::GetRaw(std::uint32_t index, std::uint32_t generation,
                                 std::type_index type) const noexcept {
    if (index == 0 || index > m_Impl->slots.size()) {
        return nullptr;
    }
    const Impl::Slot &slot = m_Impl->slots[index - 1];
    if (!slot.used || slot.generation != generation || slot.type != type) {
        return nullptr;
    }
    return slot.asset.get();
}

bool AssetManager::ReleaseRaw(std::uint32_t index, std::uint32_t generation, std::type_index type) {
    if (index == 0 || index > m_Impl->slots.size()) {
        return false;
    }
    Impl::Slot &slot = m_Impl->slots[index - 1];
    if (!slot.used || slot.generation != generation || slot.type != type || slot.references == 0) {
        Log::Warning("[assets] release ignored for a stale or mismatched handle");
        return false;
    }
    --slot.references;
    if (slot.references == 0) {
        DestroySlot(index - 1);
    }
    return true;
}

bool AssetManager::UnloadRaw(std::uint32_t index, std::uint32_t generation, std::type_index type) {
    if (index == 0 || index > m_Impl->slots.size()) {
        return false;
    }
    Impl::Slot &slot = m_Impl->slots[index - 1];
    if (!slot.used || slot.generation != generation || slot.type != type) {
        Log::Warning("[assets] unload ignored for a stale or mismatched handle");
        return false;
    }
    DestroySlot(index - 1);
    return true;
}

std::uint32_t AssetManager::GetReferenceCountRaw(std::uint32_t index, std::uint32_t generation,
                                                 std::type_index type) const {
    if (index == 0 || index > m_Impl->slots.size()) {
        return 0;
    }
    const Impl::Slot &slot = m_Impl->slots[index - 1];
    if (!slot.used || slot.generation != generation || slot.type != type) {
        return 0;
    }
    return slot.references;
}

std::uint64_t AssetManager::GetLiveAssetCount() const noexcept {
    std::uint64_t count = 0;
    for (const Impl::Slot &slot : m_Impl->slots) {
        if (slot.used) {
            ++count;
        }
    }
    return count;
}

void AssetManager::Shutdown() noexcept {
    if (!m_Impl) {
        return;
    }
    for (std::size_t i = 0; i < m_Impl->slots.size(); ++i) {
        DestroySlot(i);
    }
    // Keep generations across Shutdown/reuse so old handles cannot alias new assets.
    m_Impl->byKey.clear();
}

std::uint64_t AssetManager::GetSourceReadCount() const noexcept {
    return m_Impl ? m_Impl->sourceReads : 0;
}

std::uint32_t AssetManager::GetOwnerId() const noexcept { return m_Impl ? m_Impl->owner : 0; }

bool AssetManager::CheckOwner(std::uint32_t owner) const noexcept {
    if (owner == GetOwnerId()) {
        return true;
    }
    Log::Warning("[assets] handle from another asset manager ignored");
    return false;
}

AssetManager::RawHandle AssetManager::LoadAudio(std::string_view relativePath) {
    std::filesystem::path resolved;
    std::string error, encoded;
    auto asset = std::make_shared<AudioAsset>();
    if (!ResolvePath(relativePath, resolved))
        error = "path rejected";
    else if (ReadFile(resolved, encoded, error, m_Impl->sourceReads)) {
        ma_decoder decoder;
        auto config = ma_decoder_config_init(ma_format_f32, 2, 48000);
        if (ma_decoder_init_memory(encoded.data(), encoded.size(), &config, &decoder) ==
            MA_SUCCESS) {
            float frame[2]{};
            ma_uint64 read = 0;
            const auto result = ma_decoder_read_pcm_frames(&decoder, frame, 1, &read);
            ma_decoder_uninit(&decoder);
            if (result == MA_SUCCESS && read == 1) {
                asset->m_Data = std::make_shared<const std::vector<unsigned char>>(encoded.begin(),
                                                                                   encoded.end());
                asset->m_Channels = 2;
                asset->m_SampleRate = 48000;
                asset->MarkLoaded(std::string(relativePath));
                return InsertAsset(relativePath, std::type_index(typeid(AudioAsset)), asset);
            }
        }
        error = "invalid or empty audio (WAV/OGG/MP3 expected)";
    }
    asset->MarkPlaceholder(std::string(relativePath), error);
    Log::Warning("[audio] ", relativePath, ": ", error);
    return InsertAsset(relativePath, std::type_index(typeid(AudioAsset)), asset);
}

AssetManager::RawHandle AssetManager::LoadText(std::string_view relativePath) {
    std::filesystem::path resolved;
    std::string error;
    if (!ResolvePath(relativePath, resolved)) {
        error = "path rejected";
    } else {
        std::string text;
        if (ReadFile(resolved, text, error, m_Impl->sourceReads)) {
            auto asset = std::make_shared<TextAsset>();
            asset->m_Text = std::move(text);
            asset->MarkLoaded(std::string(relativePath));
            return InsertAsset(relativePath, std::type_index(typeid(TextAsset)), asset);
        }
    }

    Log::Error("[assets] text placeholder for ", relativePath, ": ", error);
    auto asset = std::make_shared<TextAsset>();
    asset->MarkPlaceholder(std::string(relativePath), error);
    return InsertAsset(relativePath, std::type_index(typeid(TextAsset)), asset);
}

AssetManager::RawHandle AssetManager::LoadJson(std::string_view relativePath) {
    std::filesystem::path resolved;
    std::string error;
    auto asset = std::make_shared<JsonAsset>();
    if (!ResolvePath(relativePath, resolved)) {
        error = "path rejected";
    } else {
        std::string text;
        if (ReadFile(resolved, text, error, m_Impl->sourceReads)) {
            std::string parseError;
            if (asset->Parse(text, parseError)) {
                asset->MarkLoaded(std::string(relativePath));
                return InsertAsset(relativePath, std::type_index(typeid(JsonAsset)), asset);
            }
            error = "JSON: " + parseError;
        }
    }

    Log::Error("[assets] JSON placeholder for ", relativePath, ": ", error);
    asset->MarkPlaceholder(std::string(relativePath), error);
    return InsertAsset(relativePath, std::type_index(typeid(JsonAsset)), asset);
}

AssetManager::RawHandle AssetManager::LoadTexture(std::string_view relativePath) {
    std::filesystem::path resolved;
    std::string error;
    if (!ResolvePath(relativePath, resolved)) {
        error = "path rejected";
    } else if (m_Impl->renderer == nullptr) {
        error = "no render device";
    } else {
        std::string bytes;
        if (ReadFile(resolved, bytes, error, m_Impl->sourceReads)) {
            std::vector<unsigned char> rgba;
            int width = 0;
            int height = 0;
            int channels = 0;
            std::string decodeError;
            if (Detail::DecodeImage(reinterpret_cast<const unsigned char *>(bytes.data()),
                                    bytes.size(), width, height, channels, rgba, decodeError)) {
                Render::Texture2D texture;
                Render::TextureDesc desc;
                desc.width = width;
                desc.height = height;
                desc.format = Render::TextureFormat::RGBA8;
                desc.filter = m_Impl->textureFilter;
                desc.wrap = Render::TextureWrap::ClampToEdge;
                desc.pixels = rgba.data();
                if (texture.Create(desc)) {
                    auto asset = std::make_shared<TextureAsset>();
                    asset->m_Texture = std::move(texture);
                    asset->m_Width = width;
                    asset->m_Height = height;
                    asset->m_Channels = channels;
                    asset->MarkLoaded(std::string(relativePath));
                    return InsertAsset(relativePath, std::type_index(typeid(TextureAsset)), asset);
                }
                error = "texture upload failed";
            } else {
                error = "image: " + decodeError;
            }
        }
    }

    Log::Error("[assets] texture placeholder for ", relativePath, ": ", error);
    auto asset = std::make_shared<TextureAsset>();
    if (m_Impl->renderer != nullptr) {
        static const unsigned char placeholderPixels[] = {255, 0, 255, 255, 0,   0, 0,   255,
                                                          0,   0, 0,   255, 255, 0, 255, 255};
        Render::TextureDesc desc;
        desc.width = 2;
        desc.height = 2;
        desc.format = Render::TextureFormat::RGBA8;
        desc.filter = Render::TextureFilter::Nearest;
        desc.wrap = Render::TextureWrap::ClampToEdge;
        desc.pixels = placeholderPixels;
        if (asset->m_Texture.Create(desc)) {
            asset->m_Width = 2;
            asset->m_Height = 2;
            asset->m_Channels = 4;
        } else {
            Log::Error("[assets] placeholder texture upload failed");
        }
    }
    asset->MarkPlaceholder(std::string(relativePath), error);
    return InsertAsset(relativePath, std::type_index(typeid(TextureAsset)), asset);
}

std::filesystem::path AssetManager::SourceFileRaw(std::uint32_t index, std::uint32_t generation,
                                                  std::type_index type) const {
    if (GetRaw(index, generation, type) == nullptr) {
        return {};
    }
    std::filesystem::path resolved;
    if (!ResolvePath(m_Impl->slots[index - 1].relativePath, resolved)) {
        return {};
    }
    return resolved;
}

bool AssetManager::ReloadRaw(std::uint32_t index, std::uint32_t generation, std::type_index type,
                             std::string &error) {
    error.clear();
    if (GetRaw(index, generation, type) == nullptr) {
        error = "stale or mismatched asset handle";
        return false;
    }
    Impl::Slot &slot = m_Impl->slots[index - 1];
    const std::string relative = slot.relativePath;
    std::filesystem::path resolved;
    if (!ResolvePath(relative, resolved)) {
        error = "path rejected";
        return false;
    }
    std::string bytes;
    if (!ReadFile(resolved, bytes, error, m_Impl->sourceReads)) {
        return false;
    }

    if (type == std::type_index(typeid(TextAsset))) {
        auto &asset = *static_cast<TextAsset *>(slot.asset.get());
        asset.m_Text = std::move(bytes);
        asset.MarkLoaded(relative);
    } else if (type == std::type_index(typeid(JsonAsset))) {
        JsonAsset parsed;
        std::string parseError;
        if (!parsed.Parse(bytes, parseError)) {
            error = "JSON: " + parseError;
            return false;
        }
        parsed.MarkLoaded(relative);
        *static_cast<JsonAsset *>(slot.asset.get()) = std::move(parsed);
    } else if (type == std::type_index(typeid(TextureAsset))) {
        if (m_Impl->renderer == nullptr) {
            error = "no render device";
            return false;
        }
        std::vector<unsigned char> rgba;
        int width = 0;
        int height = 0;
        int channels = 0;
        std::string decodeError;
        if (!Detail::DecodeImage(reinterpret_cast<const unsigned char *>(bytes.data()),
                                 bytes.size(), width, height, channels, rgba, decodeError)) {
            error = "image: " + decodeError;
            return false;
        }
        auto &asset = *static_cast<TextureAsset *>(slot.asset.get());
        Render::TextureDesc desc;
        desc.width = width;
        desc.height = height;
        desc.format = Render::TextureFormat::RGBA8;
        desc.filter = asset.IsPlaceholder() || !asset.m_Texture.IsValid()
                          ? m_Impl->textureFilter
                          : asset.m_Texture.GetFilter();
        desc.wrap = Render::TextureWrap::ClampToEdge;
        desc.pixels = rgba.data();
        Render::Texture2D texture;
        if (!texture.Create(desc)) {
            error = "texture upload failed";
            return false;
        }
        asset.m_Texture = std::move(texture); // releases the previous GL texture
        asset.m_Width = width;
        asset.m_Height = height;
        asset.m_Channels = channels;
        asset.MarkLoaded(relative);
    } else if (type == std::type_index(typeid(AudioAsset))) {
        ma_decoder decoder;
        auto config = ma_decoder_config_init(ma_format_f32, 2, 48000);
        if (ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder) != MA_SUCCESS) {
            error = "invalid or empty audio (WAV/OGG/MP3 expected)";
            return false;
        }
        float frame[2]{};
        ma_uint64 read = 0;
        const auto result = ma_decoder_read_pcm_frames(&decoder, frame, 1, &read);
        ma_decoder_uninit(&decoder);
        if (result != MA_SUCCESS || read != 1) {
            error = "invalid or empty audio (WAV/OGG/MP3 expected)";
            return false;
        }
        auto &asset = *static_cast<AudioAsset *>(slot.asset.get());
        // Playing voices keep the previous encoded data alive through their own reference.
        asset.m_Data =
            std::make_shared<const std::vector<unsigned char>>(bytes.begin(), bytes.end());
        asset.m_Channels = 2;
        asset.m_SampleRate = 48000;
        asset.MarkLoaded(relative);
    } else {
        error = "asset type does not support reload";
        return false;
    }
    Log::Info("[assets] reloaded ", relative);
    return true;
}

AssetManager::RawHandle AssetManager::FindCached(std::string_view path, std::type_index type) {
    const auto key = TypeKey(type) + "|" + CacheKey(path);
    auto i = m_Impl->byKey.find(key);
    if (i == m_Impl->byKey.end())
        return {};
    auto &slot = m_Impl->slots[i->second];
    if (slot.references == std::numeric_limits<std::uint32_t>::max())
        throw std::overflow_error("asset reference limit");
    ++slot.references;
    return {static_cast<std::uint32_t>(i->second + 1), slot.generation};
}
AssetManager::RawHandle AssetManager::CommitDecoded(std::string_view path, Detail::DecodedAsset d) {
    if (!d.error.empty())
        throw std::runtime_error(d.error);
    using Detail::AssetKind;
    const auto type = d.kind == AssetKind::Text    ? std::type_index(typeid(TextAsset))
                      : d.kind == AssetKind::Json  ? std::type_index(typeid(JsonAsset))
                      : d.kind == AssetKind::Audio ? std::type_index(typeid(AudioAsset))
                      : d.kind == AssetKind::Model ? std::type_index(typeid(ModelAsset))
                                                   : std::type_index(typeid(TextureAsset));
    const auto cached = FindCached(path, type);
    if (cached.index != 0)
        return cached;
    if (d.kind == AssetKind::Text) {
        auto a = std::make_shared<TextAsset>();
        a->m_Text = std::move(d.text);
        a->MarkLoaded(std::string(path));
        return InsertAsset(path, typeid(TextAsset), a);
    }
    if (d.kind == AssetKind::Json) {
        auto a = std::shared_ptr<JsonAsset>(std::move(d.json));
        a->MarkLoaded(std::string(path));
        return InsertAsset(path, typeid(JsonAsset), a);
    }
    if (d.kind == AssetKind::Audio) {
        auto a = std::make_shared<AudioAsset>();
        a->m_Data = std::make_shared<const std::vector<unsigned char>>(std::move(d.bytes));
        a->m_Channels = 2;
        a->m_SampleRate = 48000;
        a->MarkLoaded(std::string(path));
        return InsertAsset(path, typeid(AudioAsset), a);
    }
    if (!m_Impl->renderer)
        throw std::logic_error("GPU asset requires render device");
    if (d.kind == AssetKind::Model) {
        auto a = std::make_shared<ModelAsset>();
        a->m_Model = std::make_shared<Render3D::Model>(*d.model);
        a->m_Data = std::move(d.model);
        a->MarkLoaded(std::string(path));
        return InsertAsset(path, typeid(ModelAsset), a);
    }
    auto a = std::make_shared<TextureAsset>();
    Render::TextureDesc desc;
    desc.width = d.width;
    desc.height = d.height;
    desc.pixels = d.bytes.data();
    desc.format = Render::TextureFormat::RGBA8;
    desc.filter = m_Impl->textureFilter;
    desc.wrap = Render::TextureWrap::ClampToEdge;
    if (!a->m_Texture.Create(desc))
        throw std::runtime_error("texture upload failed");
    a->m_Width = d.width;
    a->m_Height = d.height;
    a->m_Channels = d.channels;
    a->MarkLoaded(std::string(path));
    return InsertAsset(path, typeid(TextureAsset), a);
}
AssetManager::RawHandle AssetManager::LoadModel(std::string_view path) {
    try {
        return CommitDecoded(path, Detail::DecodeAsset(GetRoot(), Detail::AssetKind::Model,
                                                       std::string(path), 64u * 1024u * 1024u));
    } catch (const std::exception &ex) {
        auto asset = std::make_shared<ModelAsset>();
        asset->MarkPlaceholder(std::string(path), ex.what());
        Log::Error("[assets] model: ", path, ": ", ex.what());
        return InsertAsset(path, typeid(ModelAsset), asset);
    }
}

} // namespace Engine::Assets
