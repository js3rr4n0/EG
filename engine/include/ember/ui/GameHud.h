#pragma once
// The built-in game HUD for every genre: objective, score / collectibles, timer, health, ammo,
// crosshair, prompts, messages, dialogue boxes, compass, minimap + full map (M), speedometer and the
// win / lose screens. Used by the player app and by the editor's test mode.
#include "ember/WorldMap.h"
#include <imgui.h>

namespace ember {
class Scene;
namespace ui {

struct HudContext {
    ImFont* text = nullptr;
    ImFont* title = nullptr;
    WorldMap map{512, 1024.0f};
    bool mapOpen = false;
    bool journalOpen = false;          // quest log (J)
    float elapsed = 0.0f;
    bool showHelp = true;
};

enum class HudAction { None, Restart, Quit };

// Draws into the given rectangle (whole window in a game, the viewport in the editor).
HudAction GameHud(Scene& scene, HudContext& ctx, ImVec2 origin, ImVec2 size, float dt, bool interactive = true);

} // namespace ui
} // namespace ember
