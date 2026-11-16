// PicoJsonImpl.cpp
// P07: vendored picojson is compiled only in this private translation unit.
#include "JsonParser.hpp"

#include <picojson.h>

#include <cstddef>
#include <string>
#include <utility>

namespace Engine::Assets::Detail {
namespace {

void Flatten(const picojson::value &value, const std::string &prefix, JsonMap &values) {
    if (value.is<picojson::null>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::Null;
        values[prefix] = std::move(scalar);
        return;
    }
    if (value.is<bool>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::Bool;
        scalar.boolean = value.get<bool>();
        values[prefix] = std::move(scalar);
        return;
    }
    if (value.is<double>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::Number;
        scalar.number = value.get<double>();
        values[prefix] = std::move(scalar);
        return;
    }
    if (value.is<std::string>()) {
        JsonScalar scalar;
        scalar.type = JsonScalar::Type::String;
        scalar.string = value.get<std::string>();
        values[prefix] = std::move(scalar);
        return;
    }
    if (value.is<picojson::array>()) {
        const picojson::array &array = value.get<picojson::array>();
        for (std::size_t i = 0; i < array.size(); ++i) {
            const std::string key = std::to_string(i);
            Flatten(array[i], prefix.empty() ? key : prefix + '.' + key, values);
        }
        return;
    }
    if (value.is<picojson::object>()) {
        const picojson::object &object = value.get<picojson::object>();
        for (const auto &member : object) {
            Flatten(member.second, prefix.empty() ? member.first : prefix + '.' + member.first,
                    values);
        }
    }
}

} // namespace

bool ParseJson(std::string_view text, JsonMap &values, std::string &error) {
    try {
        picojson::value root;
        const std::string input(text);
        const std::string parseError = picojson::parse(root, input);
        if (!parseError.empty()) {
            error = parseError;
            return false;
        }

        JsonMap parsed;
        if (root.is<picojson::null>()) {
            JsonScalar scalar;
            scalar.type = JsonScalar::Type::Null;
            parsed[""] = std::move(scalar);
        } else {
            Flatten(root, "", parsed);
        }
        values = std::move(parsed);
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
