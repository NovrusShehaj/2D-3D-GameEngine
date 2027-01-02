#include "Engine/Scene/AuthoringHistory.hpp"

#include <iostream>

using namespace Engine::Scene;

int main() {
    Scene scene;
    std::string error, before, after;
    const auto entity = scene.CreateEntity();
    scene.Add(entity, Identity{"crate"});
    if (!SceneSerializer::Save(scene, before, error))
        return 1;
    AuthoringHistory history(scene, 2);
    const std::string empty = R"({"format":"GameEngine.Scene","version":3,"entities":[]})";
    for (int i = 0; i < 100; ++i) {
        if (!history.Stage(empty, error) || !scene.FindByIdentity("crate").IsValid() ||
            !history.Commit(error) || scene.GetEntityCount() != 0 || !history.Undo(error) ||
            !scene.FindByIdentity("crate").IsValid() || !history.Redo(error) ||
            scene.GetEntityCount() != 0 || !history.Undo(error))
            return 2;
    }
    if (scene.IsAlive(entity) || !SceneSerializer::Save(scene, after, error) || before != after)
        return 3;
    if (!history.Stage(empty, error) || history.Stage("{", error) || history.Commit(error) ||
        !scene.FindByIdentity("crate").IsValid())
        return 4;
    if (!history.Stage(empty, error))
        return 5;
    scene.Add(scene.FindByIdentity("crate"), Tag{"changed"});
    if (history.Commit(error) || scene.GetEntityCount() != 1)
        return 6;
    auto copy = history.PlayCopy(error);
    if (!copy || !copy->DestroyEntity(copy->FindByIdentity("crate")) || scene.GetEntityCount() != 1)
        return 7;
    std::cout << "100 staged delete/undo/redo cycles; malformed/stale/play isolation passed\n";
}
