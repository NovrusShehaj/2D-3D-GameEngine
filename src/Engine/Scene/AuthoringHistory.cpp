#include "Engine/Scene/AuthoringHistory.hpp"

#include <stdexcept>

namespace Engine::Scene {
namespace {
constexpr std::size_t MaxSnapshotBytes = 4u * 1024u * 1024u;
}

AuthoringHistory::AuthoringHistory(Scene &scene, std::size_t capacity)
    : m_Scene(scene), m_Capacity(capacity) {
    if (capacity == 0 || capacity > 32)
        throw std::invalid_argument("invalid authoring history capacity");
    m_Undo.reserve(capacity);
    m_Redo.reserve(capacity);
}

bool AuthoringHistory::Capture(std::string &json, std::string &error) const {
    if (!SceneSerializer::Save(m_Scene, json, error))
        return false;
    if (json.size() > MaxSnapshotBytes) {
        error = "authoring snapshot exceeds byte limit";
        return false;
    }
    return true;
}

void AuthoringHistory::Discard() noexcept {
    m_Staged.reset();
    m_Before.clear();
}

bool AuthoringHistory::Stage(std::string_view json, std::string &error) {
    Discard();
    if (json.size() > MaxSnapshotBytes) {
        error = "authoring input exceeds byte limit";
        return false;
    }
    std::string before;
    auto candidate = std::make_unique<Scene>();
    if (!Capture(before, error) || !SceneSerializer::Load(json, *candidate, error))
        return false;
    m_Before = std::move(before);
    m_Staged = std::move(candidate);
    return true;
}

bool AuthoringHistory::Commit(std::string &error) {
    if (!m_Staged) {
        error = "no staged scene";
        return false;
    }
    std::string current;
    if (!Capture(current, error))
        return false;
    if (current != m_Before) {
        error = "scene changed since staging";
        Discard();
        return false;
    }
    if (m_Undo.size() == m_Capacity)
        m_Undo.erase(m_Undo.begin());
    m_Undo.push_back(std::move(m_Before));
    m_Redo.clear();
    m_Scene.TakeContents(*m_Staged);
    Discard();
    error.clear();
    return true;
}

bool AuthoringHistory::Restore(std::vector<std::string> &from, std::vector<std::string> &to,
                               std::string &error) {
    if (m_Staged || from.empty()) {
        error = "history unavailable while staging or empty";
        return false;
    }
    Scene candidate;
    std::string current;
    if (!Capture(current, error) || !SceneSerializer::Load(from.back(), candidate, error))
        return false;
    if (to.size() == m_Capacity)
        to.erase(to.begin());
    to.push_back(std::move(current));
    from.pop_back();
    m_Scene.TakeContents(candidate);
    return true;
}

bool AuthoringHistory::Undo(std::string &error) { return Restore(m_Undo, m_Redo, error); }
bool AuthoringHistory::Redo(std::string &error) { return Restore(m_Redo, m_Undo, error); }

std::unique_ptr<Scene> AuthoringHistory::PlayCopy(std::string &error) const {
    std::string json;
    auto copy = std::make_unique<Scene>();
    if (!Capture(json, error) || !SceneSerializer::Load(json, *copy, error))
        return nullptr;
    return copy;
}
} // namespace Engine::Scene
