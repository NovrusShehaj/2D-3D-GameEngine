// PicoJsonImpl.cpp
// P07: vendored picojson is compiled only in this private translation unit.
#include "JsonParser.hpp"

#include <picojson.h>

#include <cstddef>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace Engine::Assets::Detail {
namespace {

void Flatten(const picojson::value &value, const std::string &prefix, JsonMap &values,
             std::map<std::string, JsonKind> &kinds, std::size_t &used, std::size_t limit) {
    if (prefix.size() > 65536)
        throw std::length_error("JSON path exceeds limit");
    if (!value.is<picojson::array>() && !value.is<picojson::object>()) {
        const auto bytes = sizeof(JsonMap::value_type) + 4 * sizeof(void *) + prefix.size() + 1 +
                           (value.is<std::string>() ? value.get<std::string>().size() + 1 : 0);
        if (bytes > limit - used)
            throw std::length_error("JSON decoded budget exceeded");
        used += bytes;
    }
    if (value.is<picojson::null>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::Null;
        values[prefix] = std::move(scalar);
        kinds[prefix] = JsonKind::Null;
        return;
    }
    if (value.is<bool>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::Bool;
        scalar.boolean = value.get<bool>();
        values[prefix] = std::move(scalar);
        kinds[prefix] = JsonKind::Bool;
        return;
    }
    if (value.is<double>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::Number;
        scalar.number = value.get<double>();
        values[prefix] = std::move(scalar);
        kinds[prefix] = JsonKind::Number;
        return;
    }
    if (value.is<std::string>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::String;
        scalar.string = value.get<std::string>();
        values[prefix] = std::move(scalar);
        kinds[prefix] = JsonKind::String;
        return;
    }
    if (value.is<picojson::array>()) {
        const picojson::array &array = value.get<picojson::array>();
        // Record the container itself before recursing. An empty array has no
        // descendant that could reveal it, so without this node its length is
        // unrecoverable from the flattened scalar map alone.
        kinds[prefix] = JsonKind::Array;
        for (std::size_t i = 0; i < array.size(); ++i) {
            const std::string key = std::to_string(i);
            Flatten(array[i], prefix.empty() ? key : prefix + '.' + key, values, kinds, used,
                    limit);
        }
        return;
    }
    if (value.is<picojson::object>()) {
        const picojson::object &object = value.get<picojson::object>();
        kinds[prefix] = JsonKind::Object;
        for (const auto &member : object) {
            Flatten(member.second, prefix.empty() ? member.first : prefix + '.' + member.first,
                    values, kinds, used, limit);
        }
    }
}

} // namespace

bool ParseJson(std::string_view text, JsonMap &values, std::map<std::string, JsonKind> &kinds,
               std::string &error, std::size_t maxDecodedBytes) {
    try {
        if (maxDecodedBytes < 128)
            throw std::length_error("JSON decoded budget too small");
        std::size_t depth = 0, tokens = 0;
        bool quoted = false, escaped = false;
        for (char c : text) {
            if (quoted) {
                if (escaped)
                    escaped = false;
                else if (c == '\\')
                    escaped = true;
                else if (c == '"')
                    quoted = false;
                continue;
            }
            if (c == '"') {
                quoted = true;
                ++tokens;
            } else if (c == '{' || c == '[') {
                if (++depth > 128)
                    throw std::length_error("JSON nesting exceeds limit");
                ++tokens;
            } else if (c == '}' || c == ']') {
                if (depth == 0)
                    throw std::runtime_error("unbalanced JSON");
                --depth;
            } else if (c == ',' || c == ':')
                ++tokens;
            if (tokens > maxDecodedBytes / 128)
                throw std::length_error("JSON node budget exceeded");
        }
        picojson::value root;
        const std::string input(text);
        const std::string parseError = picojson::parse(root, input);
        if (!parseError.empty()) {
            error = parseError;
            return false;
        }

        JsonMap parsed;
        std::map<std::string, JsonKind> parsedKinds;
        if (root.is<picojson::null>()) {
            JsonScalar scalar;
            scalar.type = JsonScalar::Type::Null;
            parsed[""] = std::move(scalar);
            parsedKinds[""] = JsonKind::Null;
        } else {
            std::size_t used = 0;
            Flatten(root, "", parsed, parsedKinds, used, maxDecodedBytes);
        }
        values = std::move(parsed);
        kinds = std::move(parsedKinds);
        return true;
    } catch (const std::exception &exception) {
        error = exception.what();
        return false;
    } catch (...) {
        error = "unknown JSON parser failure";
        return false;
    }
}

} // namespace Engine::Assets::Detail
