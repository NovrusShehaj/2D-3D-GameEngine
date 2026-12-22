// SceneSerializer.cpp
// P09: canonical fixed-order JSON output and strict version handling.
#include "Engine/Scene/SceneSerializer.hpp"

#include "Engine/Assets/JsonAsset.hpp"

#include <algorithm>
#include <cmath>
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

bool Fail(std::string &error, std::string message) {
    error = std::move(message);
    return false;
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
    Assets::JsonAsset document;
    std::string parseError;
    if (!document.Parse(json, parseError)) {
        error = "JSON: " + parseError;
        return false;
    }
    if (document.GetString("format") != "GameEngine.Scene") {
        return Fail(error, "invalid scene format identifier");
    }
    const double version = document.GetNumber("version", 0.0);
    if (version > 2.0) {
        std::ostringstream message;
        message << "unsupported newer scene version: " << version << " (current 2)";
        return Fail(error, message.str());
    }
    if (version != 1.0 && version != 2.0) {
        return Fail(error, "unsupported scene version (current 2)");
    }

    // Validate every document-level requirement before touching the caller's
    // scene. A missing or wrongly-typed entities array is a corrupt document,
    // not an empty scene: rejecting it must not clear a live scene. An empty
    // array is legitimately loadable and stays valid.
    if (!document.IsArray("entities")) {
        return Fail(error, document.Has("entities") ? "entities is not an array"
                                                    : "scene has no entities array");
    }
    const std::size_t entityCount = document.GetArraySize("entities");

    // Validate all failures that can reject an entity document before clearing
    // the caller's scene, including 3D transforms and the parent graph.
    std::vector<int> parents(entityCount, -1);
    for (std::size_t i = 0; i < entityCount; ++i) {
        const std::string base = "entities." + std::to_string(i);
        if (document.Has(base + ".transform3D")) {
            if (version < 2 || document.GetArraySize(base + ".transform3D") != 10)
                return Fail(error, "invalid 3D transform");
            float v[10];
            for (std::size_t j = 0; j < 10; ++j)
                v[j] = static_cast<float>(
                    document.GetNumber(base + ".transform3D." + std::to_string(j)));
            Transform3D transform{{v[0], v[1], v[2]}, {v[3], v[4], v[5], v[6]}, {v[7], v[8], v[9]}};
            try {
                (void)transform.LocalMatrix();
            } catch (const std::exception &) {
                return Fail(error, "invalid 3D transform");
            }
        }
        if (document.Has(base + ".parent")) {
            const double parent = document.GetNumber(base + ".parent", -1);
            if (version < 2 || !std::isfinite(parent) || parent < -1 ||
                parent >= static_cast<double>(entityCount) || std::floor(parent) != parent)
                return Fail(error, "invalid/cyclic hierarchy");
            parents[i] = parent == -1 ? -1 : static_cast<int>(parent);
        }
    }
    for (std::size_t i = 0; i < entityCount; ++i) {
        if (parents[i] < 0)
            continue;
        std::size_t steps = 0;
        int parent = parents[i];
        while (parent >= 0) {
            if (parent == static_cast<int>(i) || ++steps > entityCount)
                return Fail(error, "invalid/cyclic hierarchy");
            parent = parents[static_cast<std::size_t>(parent)];
        }
    }

    scene.Clear();
    std::vector<Entity> loaded;
    loaded.reserve(entityCount);
    for (std::size_t i = 0; i < entityCount; ++i)
        loaded.push_back(scene.CreateEntity());
    for (std::size_t i = 0; i < entityCount; ++i) {
        const std::string base = "entities." + std::to_string(i);
        const Entity entity = loaded[i];

        if (document.Has(base + ".transform3D")) {
            float v[10];
            for (std::size_t j = 0; j < 10; ++j)
                v[j] = static_cast<float>(
                    document.GetNumber(base + ".transform3D." + std::to_string(j)));
            scene.Add(
                entity,
                Transform3D{{v[0], v[1], v[2]}, {v[3], v[4], v[5], v[6]}, {v[7], v[8], v[9]}});
        }
        if (document.Has(base + ".parent")) {
            const int parent = parents[i];
            if (!scene.SetParent(entity,
                                 parent < 0 ? Entity{} : loaded[static_cast<std::size_t>(parent)]))
                return Fail(error, "invalid/cyclic hierarchy");
        }
        if (document.Has(base + ".tag")) {
            Tag tag;
            tag.name = document.GetString(base + ".tag.name");
            scene.Add(entity, std::move(tag));
        }
        if (document.Has(base + ".transform")) {
            Transform2D transform;
            transform.position.x = static_cast<float>(document.GetNumber(base + ".transform.x"));
            transform.position.y = static_cast<float>(document.GetNumber(base + ".transform.y"));
            transform.scale.x =
                static_cast<float>(document.GetNumber(base + ".transform.scaleX", 1.0));
            transform.scale.y =
                static_cast<float>(document.GetNumber(base + ".transform.scaleY", 1.0));
            transform.rotation =
                static_cast<float>(document.GetNumber(base + ".transform.rotation"));
            scene.Add(entity, std::move(transform));
        }
        if (document.Has(base + ".sprite")) {
            Sprite sprite;
            sprite.texture = document.GetString(base + ".sprite.texture");
            sprite.source.x = static_cast<float>(document.GetNumber(base + ".sprite.sourceX"));
            sprite.source.y = static_cast<float>(document.GetNumber(base + ".sprite.sourceY"));
            sprite.source.width =
                static_cast<float>(document.GetNumber(base + ".sprite.sourceWidth"));
            sprite.source.height =
                static_cast<float>(document.GetNumber(base + ".sprite.sourceHeight"));
            sprite.tint.r = static_cast<float>(document.GetNumber(base + ".sprite.tintR", 1.0));
            sprite.tint.g = static_cast<float>(document.GetNumber(base + ".sprite.tintG", 1.0));
            sprite.tint.b = static_cast<float>(document.GetNumber(base + ".sprite.tintB", 1.0));
            sprite.tint.a = static_cast<float>(document.GetNumber(base + ".sprite.tintA", 1.0));
            sprite.layer = static_cast<int>(document.GetNumber(base + ".sprite.layer"));
            sprite.order = static_cast<int>(document.GetNumber(base + ".sprite.order"));
            sprite.flipX = document.GetBool(base + ".sprite.flipX");
            sprite.flipY = document.GetBool(base + ".sprite.flipY");
            scene.Add(entity, std::move(sprite));
        }
        if (document.Has(base + ".tilemap")) {
            TilemapRef tilemap;
            tilemap.map = document.GetString(base + ".tilemap.map");
            scene.Add(entity, std::move(tilemap));
        }
        if (document.Has(base + ".camera")) {
            Camera camera;
            camera.position.x = static_cast<float>(document.GetNumber(base + ".camera.x"));
            camera.position.y = static_cast<float>(document.GetNumber(base + ".camera.y"));
            camera.zoom = static_cast<float>(document.GetNumber(base + ".camera.zoom", 1.0));
            camera.primary = document.GetBool(base + ".camera.primary", true);
            scene.Add(entity, std::move(camera));
        }
    }
    error.clear();
    return true;
}

} // namespace Engine::Scene
