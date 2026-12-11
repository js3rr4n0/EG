#pragma once
#include "ember/Scene.h"
#include <string>

namespace ember {

// Scenes are stored as human-readable JSON (*.scene.json).
class SceneSerializer {
public:
    static std::string ToString(Scene& scene);
    static bool FromString(Scene& scene, const std::string& json);
    static bool Save(Scene& scene, const std::string& path);
    static bool Load(Scene& scene, const std::string& path);
    // One object as JSON (library items, copy / paste, "save to library"). The new object gets a new id.
    static std::string EntityToString(Entity e);
    static Entity EntityFromString(Scene& scene, const std::string& json);
};

} // namespace ember
