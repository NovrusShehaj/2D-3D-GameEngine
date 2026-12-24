// Identity.hpp
//
// ENG-P2-003: persistent scene identity and references.
//
// Runtime Entity handles (index + generation + world) are short-lived slots and
// are never serialized. Persistent IDs are explicit, stable project identifiers
// stored on entities as `Identity` components; references between entities are
// stored as `EntityRef` and resolved by ID in two passes.
//
// IDs are 1..128 bytes of [A-Za-z0-9_.:-]. The serializer writes them in scene
// v3 and writes parent links by ID, so reordering entities in the JSON array
// preserves hierarchy. Scene::RemapIdentities atomically remaps IDs and
// references for template instantiation, rejecting duplicate targets, unknown
// sources, invalid IDs and collisions before mutating the scene.
#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace Engine::Scene {

inline constexpr std::size_t kMaxPersistentIdLength = 128;

inline bool IsValidPersistentId(std::string_view id) noexcept {
    if (id.empty() || id.size() > kMaxPersistentIdLength) {
        return false;
    }
    for (const char character : id) {
        const bool alpha = (character >= 'A' && character <= 'Z') ||
                           (character >= 'a' && character <= 'z') ||
                           (character >= '0' && character <= '9');
        const bool punctuation =
            character == '_' || character == '.' || character == ':' || character == '-';
        if (!alpha && !punctuation) {
            return false;
        }
    }
    return true;
}

struct Identity {
    std::string id;
};

struct EntityRef {
    std::string id;
};

using IdentityMap = std::map<std::string, std::string, std::less<>>;

} // namespace Engine::Scene
