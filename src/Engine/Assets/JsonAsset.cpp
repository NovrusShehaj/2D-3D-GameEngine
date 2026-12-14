// JsonAsset.cpp
// P07: engine-facing JSON query API over the private parser.
// ENG-P0-003: typed tree lookups with escaped path segments.
#include "Engine/Assets/JsonAsset.hpp"

#include "JsonParser.hpp"

#include <cstdint>
#include <utility>

namespace Engine::Assets {

struct JsonAsset::Impl {
    Detail::JsonDocument document;
    bool valid = false;

    // Walks `path` from the root. Returns nullptr for a malformed path or a
    // missing value.
    const Detail::JsonNode *Find(std::string_view path) const noexcept {
        if (!valid || document.nodes.empty()) {
            return nullptr;
        }
        const Detail::JsonNode *node = &document.nodes.front();
        if (path.empty()) {
            return node;
        }
        std::string segment;
        std::size_t position = 0;
        try {
            while (true) {
                segment.clear();
                bool ended = true;
                while (position < path.size()) {
                    const char character = path[position++];
                    if (character == '\\') {
                        if (position >= path.size()) {
                            return nullptr; // dangling escape
                        }
                        segment.push_back(path[position++]);
                    } else if (character == '.') {
                        ended = false;
                        break;
                    } else {
                        segment.push_back(character);
                    }
                }
                node = Child(*node, segment);
                if (node == nullptr || ended) {
                    return node;
                }
            }
        } catch (...) {
            return nullptr;
        }
    }

    const Detail::JsonNode *Child(const Detail::JsonNode &parent,
                                  const std::string &segment) const noexcept {
        if (parent.kind == Detail::JsonKind::Object) {
            const auto found = parent.members.find(segment);
            return found == parent.members.end() ? nullptr : &document.nodes[found->second];
        }
        if (parent.kind != Detail::JsonKind::Array || segment.empty() ||
            (segment.size() > 1 && segment[0] == '0')) {
            return nullptr;
        }
        // Digits only increase the index, so stop as soon as it is out of range;
        // index < size <= 2^32 before each step, so index * 10 + 9 cannot wrap.
        std::size_t index = 0;
        for (const char digit : segment) {
            if (digit < '0' || digit > '9') {
                return nullptr;
            }
            index = index * 10 + static_cast<std::size_t>(digit - '0');
            if (index >= parent.elements.size()) {
                return nullptr;
            }
        }
        return &document.nodes[parent.elements[index]];
    }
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
    return Parse(text, error, Limits{});
}

bool JsonAsset::Parse(std::string_view text, std::string &error, const Limits &limits) {
    if (!m_Impl) {
        m_Impl = std::make_unique<Impl>();
    }
    m_Impl->document.nodes.clear();
    m_Impl->valid = false;
    Detail::JsonLimits parserLimits;
    parserLimits.maxDepth = limits.maxDepth;
    parserLimits.maxNodes = limits.maxNodes;
    parserLimits.maxDecodedBytes = limits.maxDecodedBytes;
    if (!Detail::ParseJson(text, m_Impl->document, error, parserLimits)) {
        m_Impl->document.nodes.clear();
        return false;
    }
    m_Impl->valid = true;
    error.clear();
    return true;
}

bool JsonAsset::Parse(std::string_view text, std::string &error, std::size_t maxDecodedBytes) {
    Limits limits;
    limits.maxDecodedBytes = maxDecodedBytes;
    return Parse(text, error, limits);
}

std::size_t JsonAsset::GetMemoryBytes() const noexcept {
    std::size_t bytes = sizeof(JsonAsset) + sizeof(Impl);
    if (m_Impl) {
        const auto &nodes = m_Impl->document.nodes;
        bytes += nodes.capacity() * sizeof(Detail::JsonNode);
        for (const auto &node : nodes) {
            bytes += node.string.capacity() + 1 + node.elements.capacity() * sizeof(std::uint32_t);
            for (const auto &member : node.members)
                bytes += member.first.capacity() + 1 + 64;
        }
    }
    return bytes;
}

bool JsonAsset::IsValid() const noexcept { return m_Impl != nullptr && m_Impl->valid; }

bool JsonAsset::Has(std::string_view path) const noexcept {
    return m_Impl != nullptr && m_Impl->Find(path) != nullptr;
}

JsonAsset::Kind JsonAsset::GetKind(std::string_view path) const noexcept {
    const Detail::JsonNode *node = m_Impl ? m_Impl->Find(path) : nullptr;
    if (node == nullptr) {
        return Kind::Missing;
    }
    switch (node->kind) {
    case Detail::JsonKind::Null:
        return Kind::Null;
    case Detail::JsonKind::Bool:
        return Kind::Bool;
    case Detail::JsonKind::Number:
        return Kind::Number;
    case Detail::JsonKind::String:
        return Kind::String;
    case Detail::JsonKind::Array:
        return Kind::Array;
    case Detail::JsonKind::Object:
        return Kind::Object;
    }
    return Kind::Missing;
}

std::size_t JsonAsset::GetArraySize(std::string_view path) const noexcept {
    const Detail::JsonNode *node = m_Impl ? m_Impl->Find(path) : nullptr;
    return node != nullptr && node->kind == Detail::JsonKind::Array ? node->elements.size() : 0;
}

std::size_t JsonAsset::GetObjectSize(std::string_view path) const noexcept {
    const Detail::JsonNode *node = m_Impl ? m_Impl->Find(path) : nullptr;
    return node != nullptr && node->kind == Detail::JsonKind::Object ? node->members.size() : 0;
}

std::vector<std::string> JsonAsset::GetKeys(std::string_view path) const {
    std::vector<std::string> keys;
    const Detail::JsonNode *node = m_Impl ? m_Impl->Find(path) : nullptr;
    if (node != nullptr && node->kind == Detail::JsonKind::Object) {
        keys.reserve(node->members.size());
        for (const auto &member : node->members) {
            keys.push_back(member.first);
        }
    }
    return keys;
}

std::string JsonAsset::GetString(std::string_view path, std::string fallback) const {
    const Detail::JsonNode *node = m_Impl ? m_Impl->Find(path) : nullptr;
    if (node == nullptr || node->kind != Detail::JsonKind::String) {
        return fallback;
    }
    return node->string;
}

double JsonAsset::GetNumber(std::string_view path, double fallback) const {
    const Detail::JsonNode *node = m_Impl ? m_Impl->Find(path) : nullptr;
    if (node == nullptr || node->kind != Detail::JsonKind::Number) {
        return fallback;
    }
    return node->number;
}

bool JsonAsset::GetBool(std::string_view path, bool fallback) const {
    const Detail::JsonNode *node = m_Impl ? m_Impl->Find(path) : nullptr;
    if (node == nullptr || node->kind != Detail::JsonKind::Bool) {
        return fallback;
    }
    return node->boolean;
}

std::string JsonAsset::EscapeKey(std::string_view key) {
    std::string escaped;
    escaped.reserve(key.size());
    for (const char character : key) {
        if (character == '.' || character == '\\') {
            escaped.push_back('\\');
        }
        escaped.push_back(character);
    }
    return escaped;
}

const char *ToString(JsonAsset::Kind kind) noexcept {
    switch (kind) {
    case JsonAsset::Kind::Missing:
        return "missing";
    case JsonAsset::Kind::Null:
        return "null";
    case JsonAsset::Kind::Bool:
        return "bool";
    case JsonAsset::Kind::Number:
        return "number";
    case JsonAsset::Kind::String:
        return "string";
    case JsonAsset::Kind::Array:
        return "array";
    case JsonAsset::Kind::Object:
        return "object";
    }
    return "?";
}

} // namespace Engine::Assets
