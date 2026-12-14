// CheckedValue.hpp
//
// ENG-P0-004/005 (F03/F08): typed, range-checked reads from a JsonAsset for
// schema decoders (scenes, Tiled maps, input bindings). A double is never cast
// to an integer or float before it is known to be finite, integral where
// required, and representable in the target range, so malformed content
// cannot trigger undefined conversions or silently wrap.
//
// Every reader returns false and writes one diagnostic naming the offending
// path ("entities.2.sprite.layer: expected an integer in [...]") into the
// error string it was constructed with. `out` is left unchanged on failure, so
// decoders can stage values and commit only when the whole document is valid.
// Optional readers succeed without touching `out` when the value is absent,
// but a present value of the wrong kind or range is still an error.
#pragma once

#include "Engine/Assets/JsonAsset.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

namespace Engine::Assets {

class CheckedReader {
  public:
    CheckedReader(const JsonAsset &document, std::string &error) noexcept
        : m_Document(document), m_Error(error) {}

    bool Object(std::string_view path);
    // Array with at most maxCount elements; `count` receives the exact size.
    bool Array(std::string_view path, std::size_t maxCount, std::size_t &count);
    bool String(std::string_view path, std::size_t maxLength, std::string &out);
    bool Bool(std::string_view path, bool &out);
    bool Integer(std::string_view path, std::int64_t min, std::int64_t max, std::int64_t &out);
    bool Int(std::string_view path, int min, int max, int &out);
    // Finite and representable as float, within [min, max].
    bool Float(std::string_view path, float min, float max, float &out);
    bool Float(std::string_view path, float &out);

    bool OptionalString(std::string_view path, std::size_t maxLength, std::string &out);
    bool OptionalBool(std::string_view path, bool &out);
    bool OptionalInt(std::string_view path, int min, int max, int &out);
    bool OptionalFloat(std::string_view path, float min, float max, float &out);
    bool OptionalFloat(std::string_view path, float &out);

    // Every member of the object at path is one of `allowed` (unescaped keys).
    bool OnlyKeys(std::string_view path, std::initializer_list<std::string_view> allowed);

    // Records a decoder-specific failure in the same "path: expected ..." form.
    bool Fail(std::string_view path, std::string_view expectation);

    const JsonAsset &GetDocument() const noexcept { return m_Document; }

  private:
    const JsonAsset &m_Document;
    std::string &m_Error;
};

// a * b without overflow and no greater than limit.
bool CheckedMultiply(std::size_t a, std::size_t b, std::size_t limit, std::size_t &out) noexcept;

} // namespace Engine::Assets
