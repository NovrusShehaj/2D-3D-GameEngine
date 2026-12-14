// PicoJsonImpl.cpp
// P07: vendored picojson is compiled only in this private translation unit.
// ENG-P0-003: picojson's tokenizer drives an engine-owned builder through its
// parse-context interface, so no picojson::value tree (which silently merges
// duplicate keys) is ever built, and every limit is enforced while parsing.
#include "JsonParser.hpp"

#include <picojson.h>

#include <cmath>
#include <cstddef>
#include <exception>
#include <limits>
#include <string>
#include <utility>

namespace Engine::Assets::Detail {
namespace {

using Input = picojson::input<const char *>;

class Builder {
  public:
    Builder(JsonDocument &document, const JsonLimits &limits)
        : m_Document(document), m_Limits(limits) {}

    bool NewNode(std::uint32_t &index) {
        if (m_Document.nodes.size() >= m_Limits.maxNodes ||
            m_Document.nodes.size() >= std::numeric_limits<std::uint32_t>::max()) {
            return Fail("JSON node budget exceeded");
        }
        if (!Charge(sizeof(JsonNode))) {
            return false;
        }
        index = static_cast<std::uint32_t>(m_Document.nodes.size());
        m_Document.nodes.emplace_back();
        return true;
    }

    bool Charge(std::size_t bytes) {
        if (bytes > m_Limits.maxDecodedBytes - m_Used) {
            return Fail("JSON decoded budget exceeded");
        }
        m_Used += bytes;
        return true;
    }

    bool Fail(std::string message) {
        if (m_Error.empty()) {
            m_Error = std::move(message);
        }
        return false;
    }

    JsonNode &Node(std::uint32_t index) { return m_Document.nodes[index]; }
    const JsonLimits &Limits() const noexcept { return m_Limits; }
    const std::string &Error() const noexcept { return m_Error; }

  private:
    JsonDocument &m_Document;
    const JsonLimits &m_Limits;
    std::size_t m_Used = 0;
    std::string m_Error;
};

// One context per value; nested values get a child context one level deeper.
class Context {
  public:
    Context(Builder &builder, std::uint32_t node, std::size_t depth) noexcept
        : m_Builder(builder), m_Node(node), m_Depth(depth) {}

    Context(const Context &) = delete;
    Context &operator=(const Context &) = delete;

    bool set_null() {
        m_Builder.Node(m_Node).kind = JsonKind::Null;
        return true;
    }
    bool set_bool(bool value) {
        JsonNode &node = m_Builder.Node(m_Node);
        node.kind = JsonKind::Bool;
        node.boolean = value;
        return true;
    }
    bool set_number(double value) {
        if (!std::isfinite(value)) {
            return m_Builder.Fail("JSON number is out of range");
        }
        JsonNode &node = m_Builder.Node(m_Node);
        node.kind = JsonKind::Number;
        node.number = value;
        return true;
    }
    template <typename Iter> bool parse_string(picojson::input<Iter> &in) {
        std::string value;
        if (!picojson::_parse_string(value, in) || !m_Builder.Charge(value.size() + 1)) {
            return false;
        }
        JsonNode &node = m_Builder.Node(m_Node);
        node.kind = JsonKind::String;
        node.string = std::move(value);
        return true;
    }
    bool parse_array_start() {
        if (!EnterContainer()) {
            return false;
        }
        m_Builder.Node(m_Node).kind = JsonKind::Array;
        return true;
    }
    template <typename Iter> bool parse_array_item(picojson::input<Iter> &in, std::size_t) {
        std::uint32_t child = 0;
        if (!m_Builder.NewNode(child) || !m_Builder.Charge(sizeof(std::uint32_t))) {
            return false;
        }
        m_Builder.Node(m_Node).elements.push_back(child);
        Context context(m_Builder, child, m_Depth + 1);
        return picojson::_parse(context, in);
    }
    bool parse_array_stop(std::size_t) { return true; }
    bool parse_object_start() {
        if (!EnterContainer()) {
            return false;
        }
        m_Builder.Node(m_Node).kind = JsonKind::Object;
        return true;
    }
    template <typename Iter>
    bool parse_object_item(picojson::input<Iter> &in, const std::string &key) {
        // Keys are compared after unescaping, so "a" and "a" collide.
        if (m_Builder.Node(m_Node).members.count(key) != 0) {
            return m_Builder.Fail("duplicate JSON object key '" + key + "'");
        }
        std::uint32_t child = 0;
        if (!m_Builder.NewNode(child) || !m_Builder.Charge(key.size() + 64)) {
            return false;
        }
        m_Builder.Node(m_Node).members.emplace(key, child);
        Context context(m_Builder, child, m_Depth + 1);
        return picojson::_parse(context, in);
    }

  private:
    bool EnterContainer() {
        if (m_Depth > m_Builder.Limits().maxDepth) {
            return m_Builder.Fail("JSON nesting exceeds the depth limit");
        }
        return true;
    }

    Builder &m_Builder;
    std::uint32_t m_Node;
    std::size_t m_Depth;
};

std::string SyntaxError(Input &in) {
    std::string message = "syntax error at line " + std::to_string(in.line()) + " near: ";
    for (int i = 0; i < 32; ++i) {
        const int character = in.getc();
        if (character == -1 || character == '\n') {
            break;
        }
        if (character >= ' ') {
            message.push_back(static_cast<char>(character));
        }
    }
    return message;
}

} // namespace

bool ParseJson(std::string_view text, JsonDocument &document, std::string &error,
               const JsonLimits &limits) {
    document.nodes.clear();
    try {
        JsonDocument parsed;
        Builder builder(parsed, limits);
        std::uint32_t root = 0;
        if (!builder.NewNode(root)) {
            error = builder.Error();
            return false;
        }
        Input in(text.data(), text.data() + text.size());
        Context context(builder, root, 1);
        // picojson ignores set_number's result, so a recorded error always wins.
        if (!picojson::_parse(context, in) || !builder.Error().empty()) {
            error = builder.Error().empty()
                        ? SyntaxError(in)
                        : builder.Error() + " at line " + std::to_string(in.line());
            return false;
        }
        in.skip_ws();
        if (in.getc() != -1) {
            error = "trailing content after the JSON value at line " + std::to_string(in.line());
            return false;
        }
        document = std::move(parsed);
        error.clear();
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
