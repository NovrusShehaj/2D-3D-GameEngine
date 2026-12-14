// SceneSerializer.cpp
// P09: canonical fixed-order JSON output and strict version handling.
#include "Engine/Scene/SceneSerializer.hpp"

#include "Engine/Assets/CheckedValue.hpp"
#include "Engine/Assets/JsonAsset.hpp"

#include <algorithm>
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
// a present field of the wrong kind or range fails the whole load. Parent links
// are recorded and applied after every entity exists so forward references and
// cycles can be rejected transactionally.
bool DecodeEntity(Assets::CheckedReader &read, const std::string &base, std::int64_t version,
                  std::size_t entityCount, std::size_t index, Scene &staged,
                  std::vector<std::int64_t> &parents, std::vector<bool> &hasParent,
                  std::vector<Entity> &entities) {
    const Assets::JsonAsset &document = read.GetDocument();
    if (!read.OnlyKeys(
            base, {"tag", "transform3D", "parent", "transform", "sprite", "tilemap", "camera"})) {
        return false;
    }
    const Entity entity = staged.CreateEntity();
    entities.push_back(entity);

    if (document.Has(base + ".tag")) {
        const std::string path = base + ".tag";
        Tag tag;
        if (!read.OnlyKeys(path, {"name"}) ||
            !read.OptionalString(path + ".name", kMaxSceneString, tag.name)) {
            return false;
        }
        staged.Add(entity, std::move(tag));
    }
    if (document.Has(base + ".transform3D")) {
        const std::string path = base + ".transform3D";
        if (version < 2)
            return read.Fail(path, "scene version 2");
        std::size_t count = 0;
        if (!read.Array(path, 10, count) || count != 10)
            return read.Fail(path, "an array of 10 numbers");
        float v[10]{};
        for (std::size_t j = 0; j < 10; ++j)
            if (!read.Float(path + "." + std::to_string(j), v[j]))
                return false;
        Transform3D transform{{v[0], v[1], v[2]}, {v[3], v[4], v[5], v[6]}, {v[7], v[8], v[9]}};
        try {
            (void)transform.LocalMatrix();
        } catch (const std::exception &) {
            return read.Fail(path, "a valid 3D transform");
        }
        staged.Add(entity, transform);
    }
    if (document.Has(base + ".parent")) {
        const std::string path = base + ".parent";
        if (version < 2)
            return read.Fail(path, "scene version 2");
        if (!read.Integer(path, -1, static_cast<std::int64_t>(entityCount) - 1, parents[index]))
            return false;
        hasParent[index] = true;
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
    error.clear();
    std::ostringstream output;
    output.imbue(std::locale::classic());
    const bool has3D = !scene.View<Transform3D>().empty() || !scene.View<Hierarchy>().empty();
    output << "{\n"
           << "  \"format\": \"GameEngine.Scene\",\n"
           << "  \"version\": " << (has3D ? 2 : 1) << ",\n"
           << "  \"entities\": [";

    const std::vector<Entity> entities = scene.GetEntities();
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const Entity entity = entities[i];
        std::vector<std::string> fields;

        if (const Tag *tag = scene.Get<Tag>(entity)) {
            fields.push_back("      \"tag\": {\"name\": \"" + Escape(tag->name) + "\"}");
        }
        if (const auto *t = scene.Get<Transform3D>(entity)) {
            try {
                (void)scene.GetWorldTransform(entity);
            } catch (const std::exception &e) {
                error = e.what();
                return false;
            }
            const float v[] = {t->position.x, t->position.y, t->position.z, t->rotation.x,
                               t->rotation.y, t->rotation.z, t->rotation.w, t->scale.x,
                               t->scale.y,    t->scale.z};
            std::string field = "      \"transform3D\": [";
            for (std::size_t j = 0; j < 10; ++j)
                field += (j ? ", " : "") + Number(v[j]);
            fields.push_back(field + "]");
        }
        if (const auto *h = scene.Get<Hierarchy>(entity); h) {
            try {
                (void)scene.GetWorldTransform(entity);
            } catch (const std::exception &e) {
                error = e.what();
                return false;
            }
            if (!h->parent.IsValid()) {
                fields.push_back("      \"parent\": -1");
            } else {
                const auto it = std::find(entities.begin(), entities.end(), h->parent);
                if (it == entities.end()) {
                    error = "stale hierarchy parent";
                    return false;
                }
                fields.push_back("      \"parent\": " +
                                 std::to_string(std::distance(entities.begin(), it)));
            }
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
            document.GetNumber("version") > 2.0) {
            std::ostringstream message;
            message.imbue(std::locale::classic());
            message << "unsupported newer scene version: " << document.GetNumber("version")
                    << " (current 2)";
            error = message.str();
            return false;
        }
        if (!read.Integer("version", 1, 2, version)) {
            error = "unsupported scene version (current 2): " + error;
            return false;
        }
        if (!read.OnlyKeys("", {"format", "version", "entities"})) {
            return false;
        }
        if (!document.Has("entities")) {
            error = "scene has no entities array";
            return false;
        }
        if (!document.IsArray("entities")) {
            error = "entities is not an array";
            return false;
        }
        std::size_t count = 0;
        if (!read.Array("entities", kMaxSceneEntities, count)) {
            return false;
        }

        Scene staged;
        std::vector<std::int64_t> parents(count, -1);
        std::vector<bool> hasParent(count, false);
        std::vector<Entity> entities;
        entities.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            if (!DecodeEntity(read, "entities." + std::to_string(i), version, count, i, staged,
                              parents, hasParent, entities)) {
                return false;
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (!hasParent[i])
                continue;
            const Entity parent =
                parents[i] < 0 ? Entity{} : entities[static_cast<std::size_t>(parents[i])];
            if (!staged.SetParent(entities[i], parent)) {
                error = "entities." + std::to_string(i) + ".parent: invalid/cyclic hierarchy";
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
