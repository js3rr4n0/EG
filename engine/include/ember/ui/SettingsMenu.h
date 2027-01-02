#pragma once
// Ready-made options screen for any Ember game (needs Dear ImGui; link the `ember_ui` library).
//
//   if (ImGui::Begin("Options")) ember::ui::SettingsMenu(&window);
//
// Renderer options apply instantly; window mode / resolution apply with the "Apply" button.
#include "ember/Renderer.h"

namespace ember {
class Window;
namespace ui {

enum MenuFlags {
    MenuFixedCamera = 8,     // no field of view and no focus blur (project.json "fixedCamera": true)
    MenuSimple = 4,          // only what a player needs: display, quality, sound, controls (project.json "settings": "simple")
    MenuNoDisplay = 1,       // hide window mode / resolution (editor viewports)
    MenuNoPerformance = 2,   // hide the Performance tab
};

// Draws the tabs inside the current ImGui window. Returns true if a setting changed this frame.
bool SettingsMenu(Window* window, int flags = 0);
// Opens that tab ("Display", "Controls"...) the next time the menu is drawn.
void SelectSettingsTab(const char* name);
// Window mode, resolution, refresh rate and vsync from the settings.
void ApplyDisplay(Window& window, const GraphicsSettings& s);
// Mouse and gamepad options from the settings (call once per frame or after loading the settings).
void ApplyControls(const GraphicsSettings& s);
// Preset suggested for the GPU in use (0 low .. 3 ultra).
int RecommendedPreset();
// F3 overlay. mode 0 = off, 1 = FPS + GPU name, 2 = + GPU time per render pass.
void PerformanceOverlay(int mode, float fps, float cpuMs);
// Call once per frame (even when nothing is drawn) to keep the frame-time history.
void RecordFrameTime(float ms);

} // namespace ui
} // namespace ember
