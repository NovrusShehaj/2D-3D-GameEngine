// JsonAsset.cpp
// P07: engine-facing JSON query API over the private flattened parser.
#include "Engine/Assets/JsonAsset.hpp"

#include "JsonParser.hpp"

#include <utility>

namespace Engine::Assets {

struct JsonAsset::Impl {
    Detail::JsonMap values;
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

bool JsonAsset::Parse(std::string_view text, std::string &error) {
    if (!m_Impl) {
        m_Impl = std::make_unique<Impl>();
    }
    m_Impl->values.clear();
    m_Impl->valid = false;
    if (!Detail::ParseJson(text, m_Impl->values, error)) {
        m_Impl->values.clear();
        return false;
    }
    m_Impl->valid = true;
    error.clear();
    return true;
}

bool JsonAsset::IsValid() const noexcept { return m_Impl != nullptr && m_Impl->valid; }

bool JsonAsset::Has(std::string_view path) const noexcept {
    if (!m_Impl) {
        return false;
    }
    return m_Impl->values.find(std::string(path)) != m_Impl->values.end();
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
