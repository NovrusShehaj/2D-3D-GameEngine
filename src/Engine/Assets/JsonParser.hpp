// JsonParser.hpp (internal)
// P07: parser boundary. picojson is confined to PicoJsonImpl.cpp; this header
// exposes only engine-owned scalar values to JsonAsset.
#pragma once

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

// Flattens objects and arrays into dotted paths ("a.b", "items.0.name").
bool ParseJson(std::string_view text, JsonMap &values, std::string &error,
               std::size_t maxDecodedBytes = 64u * 1024u * 1024u);

} // namespace Engine::Assets::Detail
