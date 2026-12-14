// JsonParser.hpp (internal)
// P07: parser boundary. picojson is confined to PicoJsonImpl.cpp; this header
// exposes only engine-owned values to JsonAsset.
//
// ENG-P0-003 (F03/F08): the document is a typed tree. Every value keeps its
// kind, and arrays/objects keep their exact element/member counts, so an empty
// container, `false`, and a missing value are distinguishable. Parsing is
// strict and bounded: duplicate object keys (including keys that only differ
// in their escapes, such as "a" and "a"), trailing content after the root
// value, numbers that overflow a double, nesting deeper than the limit, and
// documents with more nodes or decoded bytes than the limits are rejected
// before the caller sees any value.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace Engine::Assets::Detail {

enum class JsonKind : std::uint8_t { Null, Bool, Number, String, Array, Object };

struct JsonLimits {
    // Nesting depth of arrays/objects; the root container is depth 1.
    std::size_t maxDepth = 128;
    // Total values (scalars and containers, including the root).
    std::size_t maxNodes = 512u * 1024u;
    // Approximate decoded size: node records, string bytes, and keys.
    std::size_t maxDecodedBytes = 64u * 1024u * 1024u;
};

struct JsonNode {
    JsonKind kind = JsonKind::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<std::uint32_t> elements;                       // Array: node indices
    std::map<std::string, std::uint32_t, std::less<>> members; // Object: key -> node index
};

struct JsonDocument {
    std::vector<JsonNode> nodes; // nodes[0] is the root when parsing succeeded
};

// Parses exactly one JSON value (surrounded only by whitespace). On failure
// `document` is left empty and `error` names the cause and line.
bool ParseJson(std::string_view text, JsonDocument &document, std::string &error,
               const JsonLimits &limits = {});

} // namespace Engine::Assets::Detail
