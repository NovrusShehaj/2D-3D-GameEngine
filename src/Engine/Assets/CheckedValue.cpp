// CheckedValue.cpp
// ENG-P0-004/005: range-checked schema reads over JsonAsset.
#include "Engine/Assets/CheckedValue.hpp"

#include <cfloat>
#include <cmath>
#include <limits>
#include <utility>

namespace Engine::Assets {
namespace {

// Exact powers of two bracket every int64 value without a rounding cast.
constexpr double kInt64Low = -9223372036854775808.0; // -2^63
constexpr double kInt64High = 9223372036854775808.0; //  2^63

std::string Range(std::int64_t min, std::int64_t max) {
    return "[" + std::to_string(min) + ", " + std::to_string(max) + "]";
}

std::string Range(float min, float max) {
    return "[" + std::to_string(min) + ", " + std::to_string(max) + "]";
}

} // namespace

bool CheckedReader::Fail(std::string_view path, std::string_view expectation) {
    m_Error = std::string(path.empty() ? std::string_view("(root)") : path) + ": expected " +
              std::string(expectation);
    return false;
}

bool CheckedReader::Object(std::string_view path) {
    return m_Document.IsObject(path) || Fail(path, "an object");
}

bool CheckedReader::Array(std::string_view path, std::size_t maxCount, std::size_t &count) {
    if (!m_Document.IsArray(path)) {
        return Fail(path, "an array");
    }
    const std::size_t size = m_Document.GetArraySize(path);
    if (size > maxCount) {
        return Fail(path, "at most " + std::to_string(maxCount) + " elements");
    }
    count = size;
    return true;
}

bool CheckedReader::String(std::string_view path, std::size_t maxLength, std::string &out) {
    if (m_Document.GetKind(path) != JsonAsset::Kind::String) {
        return Fail(path, "a string");
    }
    std::string value = m_Document.GetString(path);
    if (value.size() > maxLength) {
        return Fail(path, "a string of at most " + std::to_string(maxLength) + " bytes");
    }
    out = std::move(value);
    return true;
}

bool CheckedReader::Bool(std::string_view path, bool &out) {
    if (m_Document.GetKind(path) != JsonAsset::Kind::Bool) {
        return Fail(path, "true or false");
    }
    out = m_Document.GetBool(path);
    return true;
}

bool CheckedReader::Integer(std::string_view path, std::int64_t min, std::int64_t max,
                            std::int64_t &out) {
    const std::string expectation = "an integer in " + Range(min, max);
    if (m_Document.GetKind(path) != JsonAsset::Kind::Number) {
        return Fail(path, expectation);
    }
    const double value = m_Document.GetNumber(path);
    if (!std::isfinite(value) || std::floor(value) != value || value < kInt64Low ||
        value >= kInt64High) {
        return Fail(path, expectation);
    }
    const auto integer = static_cast<std::int64_t>(value);
    if (integer < min || integer > max) {
        return Fail(path, expectation);
    }
    out = integer;
    return true;
}

bool CheckedReader::Int(std::string_view path, int min, int max, int &out) {
    std::int64_t value = 0;
    if (!Integer(path, min, max, value)) {
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

bool CheckedReader::Float(std::string_view path, float min, float max, float &out) {
    const std::string expectation = "a finite number in " + Range(min, max);
    if (m_Document.GetKind(path) != JsonAsset::Kind::Number) {
        return Fail(path, expectation);
    }
    const double value = m_Document.GetNumber(path);
    if (!std::isfinite(value) || std::fabs(value) > static_cast<double>(FLT_MAX)) {
        return Fail(path, expectation);
    }
    const auto narrowed = static_cast<float>(value);
    if (!(narrowed >= min && narrowed <= max)) {
        return Fail(path, expectation);
    }
    out = narrowed;
    return true;
}

bool CheckedReader::Float(std::string_view path, float &out) {
    return Float(path, -FLT_MAX, FLT_MAX, out);
}

bool CheckedReader::OptionalString(std::string_view path, std::size_t maxLength, std::string &out) {
    return !m_Document.Has(path) || String(path, maxLength, out);
}

bool CheckedReader::OptionalBool(std::string_view path, bool &out) {
    return !m_Document.Has(path) || Bool(path, out);
}

bool CheckedReader::OptionalInt(std::string_view path, int min, int max, int &out) {
    return !m_Document.Has(path) || Int(path, min, max, out);
}

bool CheckedReader::OptionalFloat(std::string_view path, float min, float max, float &out) {
    return !m_Document.Has(path) || Float(path, min, max, out);
}

bool CheckedReader::OptionalFloat(std::string_view path, float &out) {
    return !m_Document.Has(path) || Float(path, out);
}

bool CheckedReader::OnlyKeys(std::string_view path,
                             std::initializer_list<std::string_view> allowed) {
    if (!Object(path)) {
        return false;
    }
    for (const std::string &key : m_Document.GetKeys(path)) {
        bool known = false;
        for (const std::string_view candidate : allowed) {
            known = known || key == candidate;
        }
        if (!known) {
            const std::string member = path.empty()
                                           ? JsonAsset::EscapeKey(key)
                                           : std::string(path) + '.' + JsonAsset::EscapeKey(key);
            return Fail(member, "no such field (unknown key)");
        }
    }
    return true;
}

bool CheckedMultiply(std::size_t a, std::size_t b, std::size_t limit, std::size_t &out) noexcept {
    if (a != 0 && b > std::numeric_limits<std::size_t>::max() / a) {
        return false;
    }
    const std::size_t product = a * b;
    if (product > limit) {
        return false;
    }
    out = product;
    return true;
}

} // namespace Engine::Assets
