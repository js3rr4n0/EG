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

// The game maker's own HUD pieces (Game data > HUD). `selected` gets an outline (the editor's preview).
void DrawHudElements(Scene& scene, ImDrawList* dl, ImFont* text, ImFont* title, ImVec2 origin, ImVec2 size, int selected = -1);
// "{score}", "{stat:Mana}"... filled in with the values of now.
std::string FillHudText(Scene& scene, const std::string& text);

} // namespace ui
} // namespace ember
