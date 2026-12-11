#pragma once
// Title screen and pause menu drawn from the scene's MenuSettings (set in the editor: Game > Menus).
#include <imgui.h>
#include <string>

namespace ember {
class Scene;
namespace ui {

struct MenuState {
    int selected = 0;
    float time = 0.0f;
};

// Draws the menu into the rectangle. Returns the index of the button chosen this frame, or -1.
// title = true for the title screen, false for the pause menu. interactive = false for previews.
int GameMenu(const Scene& scene, bool title, MenuState& st, ImFont* text, ImFont* titleFont, ImVec2 origin, ImVec2 size, float dt,
             bool interactive = true, ImDrawList* target = nullptr);

} // namespace ui
} // namespace ember
