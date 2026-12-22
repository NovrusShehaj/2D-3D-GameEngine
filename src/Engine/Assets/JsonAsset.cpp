// JsonAsset.cpp
// P07: engine-facing JSON query API over the private flattened parser.
#include "Engine/Assets/JsonAsset.hpp"

#include "JsonParser.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <utility>

namespace Engine::Assets {

struct JsonAsset::Impl {
    Detail::JsonMap values;
    // Kind of every node the parser saw, including empty containers. GetArraySize
    // trusts this instead of inferring shape from flattened key names.
    std::map<std::string, Detail::JsonKind> kinds;
    bool valid = false;
};

JsonAsset::JsonAsset() : m_Impl(std::make_unique<Impl>()) {}

JsonAsset::~JsonAsset() = default;

JsonAsset::JsonAsset(JsonAsset &&other) noexcept
    : Asset(std::move(other)), m_Impl(std::move(other.m_Impl)) {}

JsonAsset &JsonAsset::operator=(JsonAsset &&other) noexcept {
    if (this != &other) {
        Asset::operator=(std::move(other));
        m_Impl = std::move(other.m_Impl);
    }
    return *this;
}

bool JsonAsset::Parse(std::string_view text, std::string &error, std::size_t maxDecodedBytes) {
    if (!m_Impl) {
        m_Impl = std::make_unique<Impl>();
    }
    m_Impl->values.clear();
    m_Impl->kinds.clear();
    m_Impl->valid = false;
    if (!Detail::ParseJson(text, m_Impl->values, m_Impl->kinds, error, maxDecodedBytes)) {
        m_Impl->values.clear();
        m_Impl->kinds.clear();
        return false;
    }
    if (GetMemoryBytes() > maxDecodedBytes) {
        m_Impl->values.clear();
        m_Impl->kinds.clear();
        error = "JSON retained payload exceeds budget";
        return false;
    }
    m_Impl->valid = true;
    error.clear();
    return true;
}

std::size_t JsonAsset::GetMemoryBytes() const noexcept {
    std::size_t bytes = sizeof(JsonAsset) + sizeof(Impl);
    if (m_Impl)
        for (const auto &[key, value] : m_Impl->values)
            bytes += sizeof(Detail::JsonMap::value_type) + 4 * sizeof(void *) + key.capacity() + 1 +
                     value.string.capacity() + 1;
    return bytes;
}

bool JsonAsset::IsValid() const noexcept { return m_Impl != nullptr && m_Impl->valid; }

bool JsonAsset::Has(std::string_view path) const noexcept {
    if (!m_Impl) {
        return false;
    }
    const std::string key(path);
    if (m_Impl->values.find(key) != m_Impl->values.end()) {
        return true;
    }
    const std::string prefix = key + '.';
    for (const auto &entry : m_Impl->values) {
        if (entry.first.compare(0, prefix.size(), prefix) == 0) {
            return true;
        }
    }
    return false;
}

bool JsonAsset::IsArray(std::string_view path) const noexcept {
    if (!m_Impl) {
        return false;
    }
    const auto node = m_Impl->kinds.find(std::string(path));
    return node != m_Impl->kinds.end() && node->second == Detail::JsonKind::Array;
}

std::size_t JsonAsset::GetArraySize(std::string_view path) const noexcept {
    if (!m_Impl) {
        return 0;
    }
    // Shape comes from the parser's recorded kind of the node itself. Counting
    // flattened descendant keys instead silently under-counted: an entity with no
    // recognized scalar component produces no "entities.N.<key>" entry at all, so
    // "entities": [{}, {}] measured as zero and reported a successful load.
    const std::string key(path);
    const auto node = m_Impl->kinds.find(key);
    if (node == m_Impl->kinds.end() || node->second != Detail::JsonKind::Array) {
        return 0;
    }

    // Walk the recorded children rather than the scalars, so a child carrying no
    // scalar of its own still occupies its index.
    const std::string prefix = key.empty() ? std::string{} : key + '.';
    std::size_t maximum = 0;
    bool found = false;
    for (const auto &entry : m_Impl->kinds) {
        if (entry.first.size() <= prefix.size() ||
            entry.first.compare(0, prefix.size(), prefix) != 0) {
            continue;
        }
        const std::string_view remainder(entry.first.data() + prefix.size(),
                                         entry.first.size() - prefix.size());
        std::size_t index = 0;
        std::size_t digits = 0;
        bool overflow = false;
        while (digits < remainder.size() && remainder[digits] >= '0' && remainder[digits] <= '9') {
            const std::size_t digit = static_cast<std::size_t>(remainder[digits] - '0');
            if (index > (std::numeric_limits<std::size_t>::max() - digit) / 10) {
                overflow = true; // a hostile index must not wrap to a small count
                break;
            }
            index = index * 10 + digit;
            ++digits;
        }
        if (overflow || digits == 0 || (digits < remainder.size() && remainder[digits] != '.')) {
            continue;
        }
        found = true;
        maximum = std::max(maximum, index);
    }
    return found ? maximum + 1 : 0;
}

std::string JsonAsset::GetString(std::string_view path, std::string fallback) const {
    if (!m_Impl) {
        return fallback;
    }
    const auto found = m_Impl->values.find(std::string(path));
    if (found == m_Impl->values.end() || found->second.type != Detail::JsonScalar::Type::String) {
        return fallback;
    }
    return found->second.string;
}

double JsonAsset::GetNumber(std::string_view path, double fallback) const {
    if (!m_Impl) {
        return fallback;
    }
    const auto found = m_Impl->values.find(std::string(path));
    if (found == m_Impl->values.end() || found->second.type != Detail::JsonScalar::Type::Number) {
        return fallback;
    }
    return found->second.number;
}

bool JsonAsset::GetBool(std::string_view path, bool fallback) const {
    if (!m_Impl) {
        return fallback;
    }
    const auto found = m_Impl->values.find(std::string(path));
    if (found == m_Impl->values.end() || found->second.type != Detail::JsonScalar::Type::Bool) {
        return fallback;
    }
    return found->second.boolean;
}

} // namespace Engine::Assets
