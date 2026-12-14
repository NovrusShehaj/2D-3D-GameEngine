// SceneSerializer.cpp
// P09: canonical fixed-order JSON output and strict version handling.
#include "Engine/Scene/SceneSerializer.hpp"

#include "Engine/Assets/CheckedValue.hpp"
#include "Engine/Assets/JsonAsset.hpp"

#include <climits>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace Engine::Scene {
namespace {

std::string Number(float value) {
    if (!std::isfinite(value)) {
        value = 0.0f;
    }
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(9) << value;
    return stream.str();
}

std::string Escape(std::string_view text) {
    std::string result;
    result.reserve(text.size() + 2);
    for (char character : text) {
        switch (character) {
        case '"':
            result += "\\\"";
            break;
        case '\\':
            result += "\\\\";
            break;
        case '\b':
            result += "\\b";
            break;
        case '\f':
            result += "\\f";
            break;
        case '\n':
            result += "\\n";
            break;
        case '\r':
            result += "\\r";
            break;
        case '\t':
            result += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(character) < 0x20u) {
                const char *digits = "0123456789abcdef";
                result += "\\u00";
                result += digits[(static_cast<unsigned char>(character) >> 4) & 0x0Fu];
                result += digits[static_cast<unsigned char>(character) & 0x0Fu];
            } else {
                result += character;
            }
            break;
        }
    }
    return result;
}

// ENG-P0-004: bounds for one scene document.
constexpr std::size_t kMaxSceneEntities = 1u << 20;
constexpr std::size_t kMaxSceneString = 4096;

// Decodes one entity object into `staged`. Absent fields keep their defaults;
// a present field of the wrong kind or range fails the whole load.
bool DecodeEntity(Assets::CheckedReader &read, const std::string &base, Scene &staged) {
    const Assets::JsonAsset &document = read.GetDocument();
    if (!read.OnlyKeys(base, {"tag", "transform", "sprite", "tilemap", "camera"})) {
        return false;
    }
    const Entity entity = staged.CreateEntity();

    if (document.Has(base + ".tag")) {
        const std::string path = base + ".tag";
        Tag tag;
        if (!read.OnlyKeys(path, {"name"}) ||
            !read.OptionalString(path + ".name", kMaxSceneString, tag.name)) {
            return false;
        }
        staged.Add(entity, std::move(tag));
    }
    if (document.Has(base + ".transform")) {
        const std::string path = base + ".transform";
        Transform2D transform;
        if (!read.OnlyKeys(path, {"x", "y", "scaleX", "scaleY", "rotation"}) ||
            !read.OptionalFloat(path + ".x", transform.position.x) ||
            !read.OptionalFloat(path + ".y", transform.position.y) ||
            !read.OptionalFloat(path + ".scaleX", transform.scale.x) ||
            !read.OptionalFloat(path + ".scaleY", transform.scale.y) ||
            !read.OptionalFloat(path + ".rotation", transform.rotation)) {
            return false;
        }
        staged.Add(entity, transform);
    }
    if (document.Has(base + ".sprite")) {
        const std::string path = base + ".sprite";
        Sprite sprite;
        if (!read.OnlyKeys(path,
                           {"texture", "sourceX", "sourceY", "sourceWidth", "sourceHeight", "tintR",
                            "tintG", "tintB", "tintA", "layer", "order", "flipX", "flipY"}) ||
            !read.OptionalString(path + ".texture", kMaxSceneString, sprite.texture) ||
            !read.OptionalFloat(path + ".sourceX", sprite.source.x) ||
            !read.OptionalFloat(path + ".sourceY", sprite.source.y) ||
            !read.OptionalFloat(path + ".sourceWidth", sprite.source.width) ||
            !read.OptionalFloat(path + ".sourceHeight", sprite.source.height) ||
            !read.OptionalFloat(path + ".tintR", sprite.tint.r) ||
            !read.OptionalFloat(path + ".tintG", sprite.tint.g) ||
            !read.OptionalFloat(path + ".tintB", sprite.tint.b) ||
            !read.OptionalFloat(path + ".tintA", sprite.tint.a) ||
            !read.OptionalInt(path + ".layer", INT_MIN, INT_MAX, sprite.layer) ||
            !read.OptionalInt(path + ".order", INT_MIN, INT_MAX, sprite.order) ||
            !read.OptionalBool(path + ".flipX", sprite.flipX) ||
            !read.OptionalBool(path + ".flipY", sprite.flipY)) {
            return false;
        }
        staged.Add(entity, std::move(sprite));
    }
    if (document.Has(base + ".tilemap")) {
        const std::string path = base + ".tilemap";
        TilemapRef tilemap;
        if (!read.OnlyKeys(path, {"map"}) ||
            !read.OptionalString(path + ".map", kMaxSceneString, tilemap.map)) {
            return false;
        }
        staged.Add(entity, std::move(tilemap));
    }
    if (document.Has(base + ".camera")) {
        const std::string path = base + ".camera";
        Camera camera;
        if (!read.OnlyKeys(path, {"x", "y", "zoom", "primary"}) ||
            !read.OptionalFloat(path + ".x", camera.position.x) ||
            !read.OptionalFloat(path + ".y", camera.position.y) ||
            !read.OptionalFloat(path + ".zoom", camera.zoom) ||
            !read.OptionalBool(path + ".primary", camera.primary)) {
            return false;
        }
        staged.Add(entity, camera);
    }
    return true;
}

} // namespace

bool SceneSerializer::Save(const Scene &scene, std::string &json, std::string &error) {
    (void)error;
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << "{\n"
           << "  \"format\": \"GameEngine.Scene\",\n"
           << "  \"version\": 1,\n"
           << "  \"entities\": [";

    const std::vector<Entity> entities = scene.GetEntities();
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const Entity entity = entities[i];
        std::vector<std::string> fields;

        if (const Tag *tag = scene.Get<Tag>(entity)) {
            fields.push_back("      \"tag\": {\"name\": \"" + Escape(tag->name) + "\"}");
        }
        if (const Transform2D *transform = scene.Get<Transform2D>(entity)) {
            fields.push_back("      \"transform\": {\"x\": " + Number(transform->position.x) +
                             ", \"y\": " + Number(transform->position.y) +
                             ", \"scaleX\": " + Number(transform->scale.x) +
                             ", \"scaleY\": " + Number(transform->scale.y) +
                             ", \"rotation\": " + Number(transform->rotation) + "}");
        }
        if (const Sprite *sprite = scene.Get<Sprite>(entity)) {
            fields.push_back("      \"sprite\": {\"texture\": \"" + Escape(sprite->texture) +
                             "\", \"sourceX\": " + Number(sprite->source.x) +
                             ", \"sourceY\": " + Number(sprite->source.y) +
                             ", \"sourceWidth\": " + Number(sprite->source.width) +
                             ", \"sourceHeight\": " + Number(sprite->source.height) +
                             ", \"tintR\": " + Number(sprite->tint.r) + ", \"tintG\": " +
                             Number(sprite->tint.g) + ", \"tintB\": " + Number(sprite->tint.b) +
                             ", \"tintA\": " + Number(sprite->tint.a) +
                             ", \"layer\": " + std::to_string(sprite->layer) +
                             ", \"order\": " + std::to_string(sprite->order) +
                             ", \"flipX\": " + (sprite->flipX ? "true" : "false") +
                             ", \"flipY\": " + (sprite->flipY ? "true" : "false") + "}");
        }
        if (const TilemapRef *tilemap = scene.Get<TilemapRef>(entity)) {
            fields.push_back("      \"tilemap\": {\"map\": \"" + Escape(tilemap->map) + "\"}");
        }
        if (const Camera *camera = scene.Get<Camera>(entity)) {
            fields.push_back("      \"camera\": {\"x\": " + Number(camera->position.x) +
                             ", \"y\": " + Number(camera->position.y) +
                             ", \"zoom\": " + Number(camera->zoom) +
                             ", \"primary\": " + (camera->primary ? "true" : "false") + "}");
        }

        output << (i == 0 ? "\n" : ",\n") << "    {\n";
        for (std::size_t field = 0; field < fields.size(); ++field) {
            output << fields[field] << (field + 1 < fields.size() ? "," : "") << "\n";
        }
        output << "    }";
    }
    output << (entities.empty() ? "]\n}\n" : "\n  ]\n}\n");
    json = output.str();
    return true;
}

bool SceneSerializer::Load(std::string_view json, Scene &scene, std::string &error) {
    // ENG-P0-004: decode into staged storage; `scene` changes only on success.
    try {
        Assets::JsonAsset document;
        std::string parseError;
        if (!document.Parse(json, parseError)) {
            error = "JSON: " + parseError;
            return false;
        }
        Assets::CheckedReader read(document, error);
        if (!read.Object("")) {
            return false;
        }
        if (document.GetString("format") != "GameEngine.Scene") {
            error = "invalid scene format identifier";
            return false;
        }
        std::int64_t version = 0;
        if (document.GetKind("version") == Assets::JsonAsset::Kind::Number &&
            document.GetNumber("version") > 1.0) {
            std::ostringstream message;
            message.imbue(std::locale::classic());
            message << "unsupported newer scene version: " << document.GetNumber("version")
                    << " (current 1)";
            error = message.str();
            return false;
        }
        if (!read.Integer("version", 1, 1, version)) {
            error = "unsupported scene version (current 1): " + error;
            return false;
        }
        std::size_t count = 0;
        if (!read.OnlyKeys("", {"format", "version", "entities"}) ||
            !read.Array("entities", kMaxSceneEntities, count)) {
            return false;
        }

        Scene staged;
        for (std::size_t i = 0; i < count; ++i) {
            if (!DecodeEntity(read, "entities." + std::to_string(i), staged)) {
                return false;
            }
        }
        if (staged.GetEntityCount() != count) {
            error = "scene entity count mismatch";
            return false;
        }
        scene.TakeContents(staged);
        error.clear();
        return true;
    } catch (const std::exception &exception) {
        error = std::string("scene load failed: ") + exception.what();
        return false;
    }
}

} // namespace Engine::Scene
