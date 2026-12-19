// World panel (time of day, weather, sky, fog, look) and Game panel (title, HUD, classes).
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"
#include "ember/ui/GameMenu.h"

#include <imgui.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <filesystem>
#include <cstring>

namespace editor {

static bool Text(const char* label, std::string& value, const char* hint = nullptr) {
    char buf[512];
    std::snprintf(buf, sizeof(buf), "%s", value.c_str());
    bool changed = hint ? ImGui::InputTextWithHint(label, hint, buf, sizeof(buf)) : ImGui::InputText(label, buf, sizeof(buf));
    if (changed) value = buf;
    return changed;
}

// ----------------------------------------------------------------------- world ---
void Editor::DrawWorld() {
    ImGui::Begin(WinName("World").c_str());
    auto& env = m_scene->environment;
    ImGui::PushItemWidth(-140.0f);

    ImGui::SeparatorText(T("Quick looks"));
    struct Preset { const char* icon; const char* name; float time; int weather; float clouds; float fog; };
    static const Preset presets[] = {
        {ICON_SUN, "Sunny morning", 8.5f, 0, 0.3f, 0.0008f}, {ICON_SUN, "Midday", 12.5f, 0, 0.2f, 0.0006f},
        {ICON_CLOUD_SUN, "Golden hour", 18.2f, 0, 0.35f, 0.0012f}, {ICON_MOON, "Night", 22.5f, 0, 0.3f, 0.001f},
        {ICON_CLOUD, "Cloudy", 14.0f, 1, 0.8f, 0.0015f}, {ICON_CLOUD_RAIN, "Rain", 15.0f, 2, 0.9f, 0.002f},
        {ICON_CLOUD_BOLT, "Storm", 17.0f, 3, 1.0f, 0.0025f}, {ICON_SMOG, "Fog", 9.0f, 4, 0.7f, 0.01f},
        {ICON_SNOWFLAKE, "Snow", 11.0f, 5, 0.85f, 0.003f}};
    float bw = (ImGui::GetContentRegionAvail().x - 16) / 3.0f;
    for (int i = 0; i < 9; ++i) {
        if (i % 3) ImGui::SameLine();
        if (ImGui::Button((std::string(presets[i].icon) + "  " + T(presets[i].name)).c_str(), {bw, 30})) {
            env.dayNight = true;
            env.timeOfDay = presets[i].time;
            env.weather = presets[i].weather;
            env.cloudCover = presets[i].clouds;
            env.clouds = true;
            env.drawSky = true;
            env.fogDensity = presets[i].fog;
            Snapshot();
        }
    }

    ImGui::SeparatorText(T("Time and weather"));
    ImGui::Checkbox(T("Day and night"), &env.dayNight);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("The sun and moon move with the time of day; street lamps and windows light up at night."));
    if (env.dayNight) {
        ImGui::SliderFloat(T("Time of day"), &env.timeOfDay, 0.0f, 24.0f, "%.1f h");
        float minutes = env.dayLength / 60.0f;
        if (ImGui::SliderFloat(T("A day lasts"), &minutes, 1.0f, 120.0f, "%.0f min")) env.dayLength = minutes * 60.0f;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Real minutes for a full day while playing (120 = almost frozen)."));
    }
    static const char* weathers[] = {"Clear", "Cloudy", "Rain", "Storm", "Fog", "Snow"};
    int w = glm::clamp(env.weather, 0, 5);
    if (ImGui::BeginCombo(T("Weather"), T(weathers[w]))) {
        for (int i = 0; i < 6; ++i) if (ImGui::Selectable(T(weathers[i]), i == w)) env.weather = i;
        ImGui::EndCombo();
    }
    ImGui::SliderFloat(T("Clouds"), &env.cloudCover, 0.0f, 1.0f);
    if (ImGui::TreeNode(T("Cloud shape"))) {
        ImGui::SliderFloat(T("Cloud height"), &env.cloudBase, 150.0f, 3000.0f, "%.0f m");
        ImGui::SliderFloat(T("Cloud thickness"), &env.cloudThickness, 100.0f, 2500.0f, "%.0f m");
        ImGui::SliderFloat(T("Cloud density"), &env.cloudDensity, 0.1f, 3.0f);
        ImGui::SliderFloat(T("Cloud speed"), &env.cloudSpeed, 0.0f, 6.0f);
        ImGui::TreePop();
    }
    ImGui::SliderFloat(T("Wind"), &env.windStrength, 0.0f, 3.0f);
    float windAngle = glm::degrees(std::atan2(env.windDirection.y, env.windDirection.x));
    if (ImGui::SliderFloat(T("Wind direction"), &windAngle, -180.0f, 180.0f, "%.0f deg"))
        env.windDirection = {std::cos(glm::radians(windAngle)), std::sin(glm::radians(windAngle))};
    ImGui::SliderFloat(T("Fog"), &env.fogDensity, 0.0f, 0.03f, "%.4f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat(T("Fog near the ground"), &env.fogHeightFalloff, 0.0f, 0.3f);
    ImGui::SliderFloat(T("Light rays through fog"), &env.volumetric, 0.0f, 1.0f);
    ImGui::SliderFloat(T("Hot air shimmer"), &env.heat, 0.0f, 1.0f);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("The picture wobbles like over hot sand or asphalt. Fires do it on their own up close."));
    ImGui::SliderFloat(T("Dust storm"), &env.dust, 0.0f, 1.0f);
    ImGui::Checkbox(T("Camera lens effects"), &env.lensEffects);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("While playing: rain drops gather and run down the lens, frost creeps in from the corners in the snow, "
                                  "the lens is soaked after leaving the water and dust sticks to it in a storm."));
    ImGui::Checkbox(T("Shadows"), &env.shadows);

    ImGui::SeparatorText(T("Camera look"));
    ImGui::SliderFloat(T("Brightness"), &env.exposure, 0.1f, 4.0f);
    ImGui::SliderFloat(T("Contrast"), &env.contrast, 0.5f, 1.5f);
    ImGui::SliderFloat(T("Colour"), &env.saturation, 0.0f, 2.0f);
    ImGui::SliderFloat(T("Warmth"), &env.temperature, -1.0f, 1.0f);
    ImGui::SliderFloat(T("Glow (bloom)"), &env.bloom, 0.0f, 0.3f);
    ImGui::SliderFloat(T("Sun rays"), &env.godRays, 0.0f, 2.0f);
    ImGui::SliderFloat(T("Dark corners"), &env.vignette, 0.0f, 1.0f);

    ImGui::SeparatorText(T("Art style"));
    {
        static const char* styles[] = {"None", "Pixel art", "Retro 8-bit", "Handheld green", "16-bit", "Cel shading", "Comic book",
                                       "Pencil sketch", "Watercolour", "Oil painting", "CRT arcade", "VHS tape", "Noir", "Old photo",
                                       "Night vision", "Thermal camera", "Blueprint", "128-bit era", "Impasto oil"};
        static const char* styleTips[] = {"The normal picture.",
                                          "Big square pixels and fewer colours.",
                                          "Big pixels in 16 colours with dithering, like old home computers and consoles.",
                                          "Four shades of green, like an old handheld console.",
                                          "Smaller pixels and 32 shades per colour, like 16-bit consoles.",
                                          "Cartoon look: flat bands of light and ink outlines.",
                                          "Ink outlines, bold colours and printed dots in the shadows.",
                                          "Pencil on paper: outlines and hatching in the shadows.",
                                          "Soft colours that pool on grainy paper.",
                                          "Thick brush strokes that smooth the details away.",
                                          "An arcade screen: scan lines, colour dots and curved glass.",
                                          "An old video tape: wobbling lines, colour bleeding and noise.",
                                          "Black and white with strong contrast and film grain.",
                                          "Brown old photograph with scratches.",
                                          "Green night vision goggles.",
                                          "Heat camera: warm things glow yellow, the sky is cold.",
                                          "White lines on blue paper, like a technical drawing.",
                                          "A soft 480-line picture with fine colour dithering, like GameCube and PS2 games.",
                                          "Thick oil paint on canvas: strokes that follow the shapes, paint you could touch (Pixel size = brush size)."};
        int st = std::clamp(env.style, 0, 18);
        if (ImGui::BeginCombo(T("Style"), T(styles[st]))) {
            for (int i = 0; i < 19; ++i) {
                if (ImGui::Selectable(T(styles[i]), i == st)) env.style = i;
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(styleTips[i]));
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("%s", T(styleTips[st]));
        if (st > 0) {
            ImGui::SliderFloat(T("Style strength"), &env.styleAmount, 0.0f, 1.0f, "%.2f");
            if (st >= 1 && st <= 4) ImGui::SliderFloat(T("Pixel size"), &env.stylePixel, 1.0f, 16.0f, "%.0f");
            if (st == 5 || st == 6 || st == 7 || st == 8 || st == 16) ImGui::SliderFloat(T("Outline width"), &env.styleOutline, 0.5f, 4.0f, "%.1f");
        }
        // 3.7: more styles on top, a colour table, your own shader
        ImGui::SeparatorText(T("On top"));
        int removeLayer = -1;
        for (size_t i = 0; i < env.styleLayers.size(); ++i) {
            auto& L = env.styleLayers[i];
            ImGui::PushID((int)i + 100);
            int ls = std::clamp(L.style, 0, 18);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f);
            if (ImGui::BeginCombo("##ls", T(styles[ls]))) {
                for (int k = 1; k < 19; ++k) {
                    if (ImGui::Selectable(T(styles[k]), k == ls)) L.style = k;
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(styleTips[k]));
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 34.0f);
            ImGui::SliderFloat("##la", &L.amount, 0.0f, 1.0f, "%.2f");
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_XMARK)) removeLayer = (int)i;
            ImGui::PopID();
        }
        if (removeLayer >= 0) env.styleLayers.erase(env.styleLayers.begin() + removeLayer);
        if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add a style on top")).c_str())) env.styleLayers.push_back({11, 1.0f});
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Styles stack: a VHS tape over pixel art, comic dots over noir, a CRT over anything."));
        static std::vector<std::string> luts, effects;
        static float again = 0.0f;
        if ((again -= ImGui::GetIO().DeltaTime) <= 0.0f) {
            luts = ListAssets("luts", {".png", ".cube"});
            effects = ListAssets("effects", {".glsl", ".frag"});
            again = 2.0f;
        }
        AssetCombo(T("Colour table (LUT)"), env.lut, luts);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Colour grading like films: a .cube file (Resolve, Premiere, Photoshop) or a PNG strip. Paint over luts/neutral.png in any photo editor to make your own."));
        if (!env.lut.empty()) ImGui::SliderFloat(T("Colour table strength"), &env.lutAmount, 0.0f, 1.0f, "%.2f");
        AssetCombo(T("Your own shader"), env.postShader, effects);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("A GLSL file with vec3 Effect(vec2 uv). See effects/README.txt. It reloads when you save it."));
        if (!env.postShader.empty()) {
            const std::string& err = PostShaderError();
            if (!err.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.35f, 1.0f));
                ImGui::TextWrapped("%s", err.c_str());
                ImGui::PopStyleColor();
            }
            const char* vals[] = {"Value 1", "Value 2", "Value 3", "Value 4"};
            for (int k = 0; k < 4; ++k) ImGui::SliderFloat(T(vals[k]), &env.postParams[k], 0.0f, 1.0f, "%.2f");
        }
    }

    if (ImGui::CollapsingHeader(T("Music and footsteps"))) {
        auto& so = m_scene->sound;
        static std::vector<std::string> tracks, sfx;
        if (tracks.empty()) {
            tracks = ListAssets("music", {".ogg", ".mp3", ".wav", ".flac"});
            for (auto& s : ListAssets("sounds", {".ogg", ".mp3", ".wav", ".flac"})) tracks.push_back(s);
        }
        if (sfx.empty()) sfx = ListAssets("sounds", {".ogg", ".mp3", ".wav", ".flac"});
        auto pick = [&](const char* label, std::string& v, const std::vector<std::string>& list) {
            if (ImGui::BeginCombo(label, v.empty() ? T("(none)") : v.c_str(), ImGuiComboFlags_HeightLarge)) {
                if (ImGui::Selectable(T("(none)"), v.empty())) { v.clear(); Snapshot(); }
                for (auto& s : list) if (ImGui::Selectable(s.c_str(), s == v)) { v = s; Snapshot(); }
                ImGui::EndCombo();
            }
        };
        pick(T("Music"), so.music, tracks);
        pick(T("At night"), so.nightMusic, tracks);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Plays instead after dark (with day and night on). Rules and scripts can change the music while playing."));
        ImGui::SliderFloat(T("Music volume"), &so.musicVolume, 0.0f, 1.0f);
        ImGui::SeparatorText(T("Footsteps"));
        ImGui::TextWrapped("%s", T("Characters make a step sound as they walk, from the ground under them: the Footsteps sound like setting of a model, grass on terrain, water when wading."));
        static const char* kSurf[] = {"", "Grass", "Dirt", "Stone", "Wood", "Water", "Sand", "Snow", "Metal", "Mud"};
        for (const char* s : kSurf) {
            auto it = std::find_if(so.steps.begin(), so.steps.end(), [&](auto& p) { return p.first == s; });
            std::string v = it != so.steps.end() ? it->second : "";
            std::string first = v.substr(0, v.find(';'));
            ImGui::PushID(s);
            std::string label = *s ? T(s) : T("Anywhere else");
            if (ImGui::BeginCombo(label.c_str(), v.empty() ? T("(none)") : (first + (v.find(';') != std::string::npos ? " +" : "")).c_str(), ImGuiComboFlags_HeightLarge)) {
                if (ImGui::Selectable(T("(none)"), v.empty())) { if (it != so.steps.end()) so.steps.erase(it); Snapshot(); }
                else for (auto& f : sfx) {
                    if (!ImGui::Selectable(f.c_str(), v.find(f) != std::string::npos)) continue;
                    // the files that differ only by a number become one set (step_1, step_2...)
                    auto stemOf = [](std::string n) {
                        n = n.substr(0, n.rfind('.'));
                        while (!n.empty() && (std::isdigit((unsigned char)n.back()) || n.back() == '_' || n.back() == '-')) n.pop_back();
                        return n;
                    };
                    std::string stem = stemOf(f), set;
                    for (auto& g : sfx) if (stemOf(g) == stem) set += (set.empty() ? "" : ";") + g;
                    if (set.empty()) set = f;
                    if (it != so.steps.end()) it->second = set; else so.steps.push_back({s, set});
                    Snapshot();
                    break;
                }
                ImGui::EndCombo();
            }
            ImGui::PopID();
        }
        ImGui::SliderFloat(T("Step volume"), &so.stepVolume, 0.0f, 1.0f);
        ImGui::Checkbox(T("Everyone makes footsteps"), &so.everyoneSteps);
    }

    if (ImGui::CollapsingHeader(T("Navigation"))) {
        auto& nav = m_scene->navigation;
        ImGui::TextWrapped("%s", T("Characters find their way around walls on their own. For big levels with several floors (stairs, ramps, upstairs rooms), map where they can walk once: long walks and walks to another floor then use the map."));
        if (ImGui::Checkbox(T("Map the level when the game starts"), &nav.bake)) Snapshot();
        if (ImGui::SliderFloat(T("Cell size"), &nav.cell, 0.25f, 1.5f, "%.2f m")) Snapshot();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Smaller cells fit through narrower gaps but take longer to map."));
        if (ImGui::Button((std::string(ICON_ROUTE) + "  " + T("Map it now")).c_str())) { m_scene->BakeNavigation(); m_showNav = true; }
        ImGui::SameLine();
        ImGui::Checkbox(T("Show it in the view"), &m_showNav);
        if (const LevelNav* ln = m_scene->LevelNavigation())
            ImGui::TextDisabled(T("%d x %d cells of %.2f m, %d places to stand, up to %d floors (%.0f ms)"), ln->nx, ln->nz, ln->cell, ln->walkable, ln->layers, ln->bakeMs);
        else
            ImGui::TextDisabled("%s", T("Not mapped yet."));
    }

    if (ImGui::CollapsingHeader(T("Advanced"))) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s", m_scene->name.c_str());
        if (ImGui::InputText(T("Level name"), buf, sizeof(buf))) m_scene->name = buf;
        ImGui::DragFloat3(T("Gravity"), glm::value_ptr(m_scene->gravity), 0.1f);
        ImGui::Checkbox(T("Draw sky"), &env.drawSky);
        ImGui::SameLine();
        ImGui::Checkbox(T("Cloud layer"), &env.clouds);
        ImGui::ColorEdit3(T("Sky top"), glm::value_ptr(env.skyTop));
        ImGui::ColorEdit3(T("Horizon"), glm::value_ptr(env.skyHorizon));
        ImGui::ColorEdit3(T("Background"), glm::value_ptr(env.clearColor));
        if (!env.dayNight) ImGui::DragFloat3(T("Sun direction"), glm::value_ptr(env.sunDirection), 0.01f, -1.0f, 1.0f);
        ImGui::ColorEdit3(T("Sun colour"), glm::value_ptr(env.sunColor));
        ImGui::SliderFloat(T("Sun strength"), &env.sunIntensity, 0.0f, 3.0f);
        ImGui::ColorEdit3(T("Ambient light"), glm::value_ptr(env.ambient));
        ImGui::SliderFloat(T("Ambient strength"), &env.ambientIntensity, 0.0f, 3.0f);
        ImGui::DragFloat(T("Shadow distance"), &env.shadowDistance, 0.5f, 5.0f, 300.0f);
        ImGui::ColorEdit3(T("Fog colour"), glm::value_ptr(env.fogColor));
        ComboT(T("Tonemapper"), &env.tonemap, {"None (2D / flat colours)", "ACES Filmic", "Soft"});
    }
    ImGui::PopItemWidth();
    ImGui::End();
}

// ------------------------------------------------------------------------ game ---
void Editor::DrawGame() {
    ImGui::Begin(WinName("Game").c_str());
    ImGui::PushItemWidth(-160.0f);
    ImGui::SeparatorText(T("On screen"));
    Text(T("Game title"), m_scene->hudTitle, "MY GAME");
    Text(T("Objective"), m_scene->hudObjective, T("What the player has to do"));
    auto& h = m_scene->hud;
    ImGui::Checkbox(T("Health bar"), &h.health); ImGui::SameLine(200);
    ImGui::Checkbox(T("Compass"), &h.compass);
    ImGui::Checkbox(T("Minimap + map (M)"), &h.minimap); ImGui::SameLine(200);
    ImGui::Checkbox(T("Crosshair"), &h.crosshair);
    ImGui::Checkbox(T("Score"), &h.score); ImGui::SameLine(200);
    ImGui::Checkbox(T("Timer"), &h.timer);
    if (h.score) Text(T("Score name"), h.scoreLabel, "Coins, Relics, Kills...");

    DrawMenusEditor();

    ImGui::SeparatorText(T("Character classes"));
    ImGui::Checkbox(T("'Choose your class' screen at the start"), &h.classSelect);
    ImGui::TextWrapped("%s", T("Classes give the hero its health, stamina, mana, speed, attack and weapons. Change them or make your own."));
    if (m_scene->classes.empty()) {
        if (ImGui::Button((std::string(ICON_PEN_TO_SQUARE "  ") + T("Customise the classes")).c_str(), {-1, 28})) m_scene->classes = Scene::DefaultClasses();
        ImGui::TextDisabled("%s", T("Using the built-in five: Adventurer, Warrior, Archer, Mage, Rogue."));
    } else {
        int remove = -1, dup = -1;
        for (size_t i = 0; i < m_scene->classes.size(); ++i) {
            auto& c = m_scene->classes[i];
            ImGui::PushID((int)i);
            ImGui::ColorButton("##col", ImVec4(c.color.r, c.color.g, c.color.b, 1.0f), ImGuiColorEditFlags_NoTooltip, {14, 14});
            ImGui::SameLine();
            bool open = ImGui::TreeNodeEx("##cls", ImGuiTreeNodeFlags_SpanAvailWidth, "%d. %s", (int)i + 1, c.name.c_str());
            if (open) {
                Text(T("Name"), c.name);
                Text(T("Description"), c.description);
                ImGui::ColorEdit3(T("Card colour"), glm::value_ptr(c.color));
                ImGui::DragFloat(T("Health"), &c.hp, 1.0f, 1.0f, 2000.0f, "%.0f");
                ImGui::DragFloat(T("Stamina"), &c.stamina, 1.0f, 0.0f, 1000.0f, "%.0f");
                ImGui::DragFloat(T("Mana"), &c.mana, 1.0f, 0.0f, 1000.0f, "%.0f");
                ImGui::SliderFloat(T("Speed"), &c.speed, 0.3f, 2.5f, "x%.2f");
                ImGui::SliderInt(T("Jumps in the air"), &c.jumps, 1, 4);
                ComboT(T("Attack"), &c.attack, {"Melee (sword / fists)", "Bow (right click aims)", "Magic (fireballs)"});
                if (c.attack == 0) {
                    ImGui::DragFloat(T("Hit damage"), &c.damage, 0.5f, 0.0f, 500.0f, "%.0f");
                    ImGui::Checkbox(T("Can block (right click)"), &c.canBlock);
                } else {
                    ImGui::DragFloat(T(c.attack == 1 ? "Arrow damage" : "Fireball damage"), &c.spellDamage, 0.5f, 0.0f, 1000.0f, "%.0f");
                    if (c.attack == 2) ImGui::DragFloat(T("Mana per fireball"), &c.spellCost, 0.5f, 0.0f, 500.0f, "%.0f");
                }
                ImGui::SliderFloat(T("Attack speed"), &c.attackSpeed, 0.3f, 3.0f, "x%.2f");
                ImGui::Checkbox(T("Healing spell (Q, uses mana)"), &c.healSpell);
                if (c.healSpell) ImGui::DragFloat(T("Heal amount / mana"), &c.healCost, 0.5f, 1.0f, 500.0f, "%.0f");
                ImGui::DragFloat(T("Dodge stamina cost"), &c.dodgeCost, 0.5f, 0.0f, 200.0f, "%.0f");
                static const std::vector<std::string> gear = {"Sword", "Shield", "Bow", "Staff", "Glider"};
                auto gearCombo = [&](const char* label, std::string& v) {
                    if (ImGui::BeginCombo(label, v.empty() ? T("(empty hand)") : v.c_str())) {
                        if (ImGui::Selectable(T("(empty hand)"), v.empty())) v.clear();
                        for (auto& g : gear) if (ImGui::Selectable(g.c_str(), g == v)) v = g;
                        for (auto& m : ListAssets("models", {".glb", ".gltf", ".fbx", ".obj"})) if (ImGui::Selectable(m.c_str(), m == v)) v = m;
                        ImGui::EndCombo();
                    }
                };
                gearCombo(T("Right hand"), c.weaponRight);
                gearCombo(T("Left hand"), c.weaponLeft);
                if (ImGui::SmallButton((std::string(ICON_CLONE " ") + T("Duplicate")).c_str())) dup = (int)i;
                ImGui::SameLine();
                if (ImGui::SmallButton((std::string(ICON_TRASH " ") + T("Delete")).c_str())) remove = (int)i;
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
        if (dup >= 0) { auto c = m_scene->classes[dup]; c.name += " 2"; m_scene->classes.insert(m_scene->classes.begin() + dup + 1, c); Snapshot(); }
        if (remove >= 0 && m_scene->classes.size() > 1) { m_scene->classes.erase(m_scene->classes.begin() + remove); Snapshot(); }
        if (ImGui::Button((std::string(ICON_PLUS "  ") + T("New class")).c_str())) {
            Scene::CharacterClass c;
            c.name = T("New class");
            c.description = T("Describe it here.");
            m_scene->classes.push_back(c);
            Snapshot();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Back to the built-in five"))) { m_scene->classes.clear(); Snapshot(); }
    }
    ImGui::PopItemWidth();
    ImGui::End();
}

// Title screen and pause menu: what they say, how they look, which buttons and what each one does, with a preview.
void Editor::DrawMenusEditor() {
    ImGui::SeparatorText(T("Menus"));
    auto& m = m_scene->menus;
    static int which = 0;   // 0 title screen, 1 pause menu
    ImGui::Checkbox(T("Title screen when the game starts"), &m.titleScreen);
    ComboT(T("Edit"), &which, {"Title screen", "Pause menu"});
    if (which == 0) {
        Text(T("Title"), m.title, m_scene->name.c_str());
        Text(T("Subtitle"), m.subtitle, T("Press Play to begin"));
        ImGui::Checkbox(T("Camera drifts slowly behind the title"), &m.slowCamera);
    } else {
        Text(T("Title"), m.pauseTitle, "PAUSED");
    }
    ComboT(T("Layout"), &m.layout, {"Centred", "Left column", "Bottom left", "Right column"});
    ComboT(T("Buttons"), &m.buttonStyle, {"Plain text", "Boxes", "Underlined", "Pills"});
    ImGui::ColorEdit3(T("Accent colour"), &m.accent.x);
    ImGui::ColorEdit3(T("Text colour"), &m.textColor.x);
    ImGui::SliderFloat(T("Darken the world"), &m.dim, 0.0f, 0.95f);
    ImGui::SliderFloat(T("Title size"), &m.titleSize, 24.0f, 140.0f, "%.0f");
    {   // the game's own fonts for menus and the HUD (3.7)
        static std::vector<std::string> fonts;
        static float again = 0.0f;
        if ((again -= ImGui::GetIO().DeltaTime) <= 0.0f) {
            fonts.clear();
            for (auto& f : ListAssets("fonts", {".ttf", ".otf"})) if (f.find("FontAwesome") == std::string::npos) fonts.push_back(f);
            again = 3.0f;
        }
        auto fontCombo = [&](const char* label, std::string& value) {
            std::string shown = value.empty() ? std::string(T("The engine's")) : std::filesystem::path(value).stem().string();
            if (ImGui::BeginCombo(label, shown.c_str())) {
                if (ImGui::Selectable(T("The engine's"), value.empty())) value.clear();
                for (auto& f : fonts) if (ImGui::Selectable(std::filesystem::path(f).stem().string().c_str(), f == value)) value = f;
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("For the HUD, the menus and messages. Put more .ttf fonts in the fonts folder."));
        };
        fontCombo(T("Text font"), m_scene->hud.font);
        fontCombo(T("Title font"), m_scene->hud.titleFont);
    }
    auto& list = which == 0 ? m.titleButtons : m.pauseButtons;
    static std::vector<std::string> levels;
    static float refresh = 0.0f;
    if ((refresh -= ImGui::GetIO().DeltaTime) <= 0.0f) { levels = ListAssets(m_projectDir.empty() ? "scenes" : "levels", {".scene.json"}); refresh = 3.0f; }
    int remove = -1, up = -1;
    for (size_t i = 0; i < list.size(); ++i) {
        auto& b = list[i];
        ImGui::PushID((int)i);
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s", b.label.c_str());
        ImGui::SetNextItemWidth(150.0f);
        if (ImGui::InputText("##label", buf, sizeof(buf))) b.label = buf;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.0f);
        const char* acts[] = {T(which == 0 ? "Start the game" : "Back to the game"), T("Settings"), T("Quit"), T("Restart the level"), T("Load a level"),
                              T("Save the game"), T("Load the saved game")};
        if (ImGui::BeginCombo("##act", acts[glm::clamp(b.action, 0, 6)])) {
            for (int k = 0; k < 7; ++k) if (ImGui::Selectable(acts[k], k == b.action)) b.action = k;
            ImGui::EndCombo();
        }
        if (b.action == 4) { ImGui::SameLine(); ImGui::SetNextItemWidth(160.0f); AssetCombo("##lvl", b.arg, levels); }
        ImGui::SameLine();
        if (i > 0 && ImGui::SmallButton(ICON_ARROW_UP)) up = (int)i;
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
        ImGui::PopID();
    }
    if (remove >= 0) list.erase(list.begin() + remove);
    if (up > 0) std::swap(list[up], list[up - 1]);
    if (list.size() < 8 && ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add a button")).c_str())) list.push_back({T("New button"), 1, ""});
    // live preview
    ImGui::TextDisabled("%s", T("Preview"));
    float pw = ImGui::GetContentRegionAvail().x, ph = pw * 9.0f / 16.0f;
    ImGui::BeginChild("##menupreview", {pw, ph}, ImGuiChildFlags_Borders);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilledMultiColor(p0, {p0.x + pw, p0.y + ph}, IM_COL32(60, 80, 110, 255), IM_COL32(60, 80, 110, 255),
                                                        IM_COL32(110, 90, 70, 255), IM_COL32(110, 90, 70, 255));
    static ui::MenuState preview;
    preview.time = 10.0f;
    ui::GameMenu(*m_scene, which == 0, preview, ui::GameFont(m_scene->hud.font, ImGui::GetFont()), ui::GameFont(m_scene->hud.titleFont, ImGui::GetFont()),
                 p0, {pw, ph}, 0.0f, false, ImGui::GetWindowDrawList());
    ImGui::EndChild();
}

} // namespace editor
