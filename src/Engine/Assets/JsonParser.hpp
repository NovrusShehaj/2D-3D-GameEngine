// JsonParser.hpp (internal)
// P07: parser boundary. picojson is confined to PicoJsonImpl.cpp; this header
// exposes only engine-owned scalar values to JsonAsset.
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace Engine::Assets::Detail {

struct JsonScalar {
    enum class Type { Null, Bool, Number, String };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
};

using JsonMap = std::map<std::string, JsonScalar>;

// The kind of the JSON value stored at one dotted path. Flattening keeps only
// scalars, so a container's own node is recorded separately from its children:
// "entities" is Array even when "entities.0" has no scalar descendants.
enum class JsonKind { Absent, Null, Bool, Number, String, Array, Object };

// Flattens objects and arrays into dotted paths ("a.b", "items.0.name").
// kinds receives the original kind of every node, including containers with no
// scalar children, so an empty array or object stays distinguishable from a
// path that was never present. This is what makes array length recoverable.
bool ParseJson(std::string_view text, JsonMap &values,
               std::map<std::string, JsonKind> &kinds, std::string &error,
               std::size_t maxDecodedBytes = 64u * 1024u * 1024u);

} // namespace Engine::Assets::Detail
