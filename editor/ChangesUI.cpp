// Details sections and Game data tabs of 3.5: growth (stages), forms (transformations) and the HUD designer.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"
#include "ember/ui/GameHud.h"

#include <imgui.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <functional>

namespace editor {

using namespace ember;

namespace {

void Note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

bool ItemPick(const char* label, std::string& item, const Scene& s) {
    bool changed = false;
    if (ImGui::BeginCombo(label, item.empty() ? T("(none)") : item.c_str())) {
        if (ImGui::Selectable(T("(none)"), item.empty())) { item.clear(); changed = true; }
        for (auto& d : s.itemDefs) if (ImGui::Selectable(d.name.c_str(), d.name == item)) { item = d.name; changed = true; }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Items are made in the Items tab"));
    return changed;
}

GrowthStage Stage(const char* mesh, float scale, glm::vec4 color = glm::vec4(0.0f)) {
    GrowthStage s;
    s.mesh = mesh;
    s.scale = scale;
    if (color.a > 0.0f) { s.color = color; s.tint = true; }
    return s;
}

struct GrowthPreset { const char* name; std::function<std::vector<GrowthDef>()> make; };
const std::vector<GrowthPreset>& GrowthPresets() {
    static std::vector<GrowthPreset> p = {
        {"The five farm crops", [] {
             std::vector<GrowthDef> v;
             struct C { const char* name; float days; bool regrows; };
             for (C c : {C{"Turnip", 1, false}, C{"Potato", 2, false}, C{"Tomato", 2, true}, C{"Corn", 2, true}, C{"Pumpkin", 3, false}}) {
                 GrowthDef d;
                 d.name = c.name; d.perStage = c.days; d.needsWater = true; d.seasons = {"Spring", "Summer", "Fall"};
                 d.seed = std::string(c.name) + " seeds"; d.harvest = c.name; d.regrowTo = c.regrows ? 2 : -1;
                 for (int k = 0; k < 4; ++k) d.stages.push_back(Stage((std::string("Crop ") + c.name + " " + std::to_string(k)).c_str(), 1.0f));
                 v.push_back(d);
             }
             return v; }},
        {"Fruit tree (grows back)", [] {
             GrowthDef d;
             d.name = "Apple tree"; d.perStage = 2; d.harvest = "Apple"; d.harvestCount = 3; d.regrowTo = 2;
             d.stages = {Stage("Tree 1", 0.3f), Stage("Tree 1", 0.6f), Stage("Tree 1", 1.0f), Stage("Tree 1", 1.0f, {1.0f, 0.55f, 0.5f, 1.0f})};
             return std::vector<GrowthDef>{d}; }},
        {"Building under construction", [] {
             GrowthDef d;
             d.name = "Construction"; d.perStage = 20; d.byTime = true;
             d.stages = {Stage("", 0.25f, {0.55f, 0.45f, 0.35f, 1}), Stage("", 0.55f, {0.7f, 0.6f, 0.45f, 1}), Stage("", 0.8f, {0.82f, 0.75f, 0.6f, 1}),
                         Stage("", 1.0f, {0.95f, 0.92f, 0.85f, 1})};
             return std::vector<GrowthDef>{d}; }},
        {"Egg that hatches", [] {
             GrowthDef d;
             d.name = "Egg"; d.perStage = 15; d.byTime = true;
             d.stages = {Stage("Sphere", 0.35f, {0.95f, 0.92f, 0.85f, 1}), Stage("Sphere", 0.4f, {0.9f, 0.85f, 0.7f, 1}), Stage("Capsule", 0.45f, {1.0f, 0.85f, 0.3f, 1})};
             return std::vector<GrowthDef>{d}; }},
    };
    return p;
}

FormDef Form(const char* name, const char* key, const char* mesh, float scale, float speed, glm::vec4 color = glm::vec4(0.0f)) {
    FormDef f;
    f.name = name; f.key = key; f.mesh = mesh; f.scale = scale; f.speed = speed;
    if (color.a > 0.0f) { f.color = color; f.tint = true; }
    return f;
}
struct FormPreset { const char* name; std::function<FormDef()> make; };
const std::vector<FormPreset>& FormPresets() {
    static std::vector<FormPreset> p = {
        {"Beast (faster, claws)", [] {
             FormDef f = Form("Beast", "T", "", 1.2f, 1.5f, {0.45f, 0.32f, 0.25f, 1});
             f.replaceAbilities = true;
             AbilityDef claw; claw.name = "Claws"; claw.kind = (int)AbilityKind::Melee; claw.key = "Mouse Left"; claw.damage = 30; claw.range = 2.0f; claw.cooldown = 0.35f;
             f.abilities = {claw};
             f.duration = 20; f.cooldown = 10; f.effect = "Smoke";
             return f; }},
        {"Ball (small and quick)", [] {
             FormDef f = Form("Ball", "C", "Sphere", 0.45f, 1.6f, {0.9f, 0.55f, 0.15f, 1});
             f.replaceAbilities = true;
             AbilityDef bomb; bomb.name = "Bomb"; bomb.kind = (int)AbilityKind::Area; bomb.key = "Mouse Left"; bomb.damage = 25; bomb.radius = 2.5f; bomb.cooldown = 1.0f;
             bomb.effect = "Fire"; bomb.anim = "";
             f.abilities = {bomb};
             f.cooldown = 0.5f;
             return f; }},
        {"Giant", [] {
             FormDef f = Form("Giant", "G", "", 2.0f, 0.8f);
             f.stats = {{"Health", 50}};
             f.duration = 15; f.cooldown = 20; f.effect = "Debris Dust";
             return f; }},
        {"Super mode (costs mana)", [] {
             FormDef f = Form("Super", "Z", "", 1.05f, 1.35f, {1.0f, 0.85f, 0.3f, 1});
             f.costStat = "Mana"; f.cost = 30; f.duration = 12; f.cooldown = 15; f.effect = "Fire";
             return f; }},
    };
    return p;
}

[[maybe_unused]] const char* kChangesTexts[] = {"The five farm crops", "Fruit tree (grows back)", "Building under construction", "Egg that hatches",
    "Beast (faster, claws)", "Ball (small and quick)", "Giant", "Super mode (costs mana)", "Text", "Bar", "Picture", "Panel",
    "Gold counter", "Mana bar", "Day and time", "Level", "Top left", "Top", "Top right", "Left", "Middle", "Right", "Bottom left", "Bottom",
    "Bottom right"};

}   // namespace

// ============================================================ Details ===
void Editor::DetailsChanges(Entity e) {
    Scene& s = *m_scene;
    if (auto* g = e.TryGet<GrowthComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_SEEDLING "  ") + T("Growth") + "###growth").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Goes through the stages of a kind of growth (Game data > Growth)."));
        if (open) {
            ImGui::PushItemWidth(-150.0f);
            if (ImGui::BeginCombo(T("Kind"), g->kind.empty() ? T("(none)") : g->kind.c_str())) {
                for (auto& d : s.growthDefs) if (ImGui::Selectable(d.name.c_str(), d.name == g->kind)) { g->kind = d.name; g->shown = -1; }
                ImGui::EndCombo();
            }
            const GrowthDef* d = s.FindGrowth(g->kind);
            if (d && !d->stages.empty()) {
                int st = g->stage + 1;
                if (ImGui::SliderInt(T("Stage"), &st, 1, (int)d->stages.size())) { g->stage = st - 1; g->shown = -1; s.SetGrowthStage(e, g->stage); }
            } else Note(T("Make kinds of growth in Game data > Growth."));
            ImGui::Checkbox(T("Watered today"), &g->watered);
            ImGui::PopItemWidth();
            Note(T("Interactions or rules can Harvest and Water it; \"When it grows\" rules run at each stage."));
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove growth")).c_str())) { e.Remove<GrowthComponent>(); Snapshot(); }
        }
    }
    if (auto* f = e.TryGet<FormsComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_WAND_MAGIC_SPARKLES "  ") + T("Forms") + "###forms").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Transformations: another look, size, speed and abilities, on a key or from a rule."));
        if (open) {
            ImGui::Checkbox(T("The player changes with the keys"), &f->playerKeys);
            int remove = -1;
            for (size_t i = 0; i < f->forms.size(); ++i) {
                auto& d = f->forms[i];
                ImGui::PushID((int)i);
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.15f, 0.13f, 0.18f, 1.0f));
                ImGui::BeginChild("##f", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
                bool node = ImGui::TreeNodeEx("##n", ImGuiTreeNodeFlags_DefaultOpen * (f->forms.size() < 3), "%s   (%s)", d.name.c_str(),
                                              d.key.empty() ? T("rules only") : d.key.c_str());
                ImGui::SameLine(ImGui::GetContentRegionAvail().x - 4);
                if (ImGui::SmallButton(ICON_TRASH)) remove = (int)i;
                if (node) {
                    ImGui::PushItemWidth(-150.0f);
                    TextField(T("Name"), d.name);
                    TextField(T("Key"), d.key, "T, C, 4...");
                    TextField(T("Model"), d.mesh, T("empty = keep"));
                    ImGui::Checkbox(T("Colour"), &d.tint);
                    if (d.tint) { ImGui::SameLine(); ImGui::ColorEdit4("##col", glm::value_ptr(d.color), ImGuiColorEditFlags_NoInputs); }
                    ImGui::SliderFloat(T("Size"), &d.scale, 0.1f, 5.0f, "x%.2f");
                    ImGui::SliderFloat(T("Speed"), &d.speed, 0.1f, 4.0f, "x%.2f");
                    ImGui::DragFloat(T("Lasts"), &d.duration, 0.2f, 0.0f, 3600.0f, d.duration > 0.0f ? "%.0f s" : T("until changed back"));
                    ImGui::DragFloat(T("Cooldown"), &d.cooldown, 0.1f, 0.0f, 600.0f, "%.1f s");
                    ImGui::SetNextItemWidth(110.0f);
                    TextField("##cs", d.costStat, T("Mana, Energy..."));
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(70.0f);
                    ImGui::DragFloat(T("Cost"), &d.cost, 0.2f, 0.0f, 10000.0f, "%.0f");
                    TextField(T("Effect"), d.effect, "Sparks, Smoke, Fire...");
                    ImGui::PopItemWidth();
                    Note(T("Changes the stats once, when it changes:"));
                    ImGui::PushID("stats");
                    int rm = -1;
                    for (size_t k = 0; k < d.stats.size(); ++k) {
                        ImGui::PushID((int)k);
                        ImGui::SetNextItemWidth(120.0f); TextField("##s", d.stats[k].stat, "Health");
                        ImGui::SameLine(); ImGui::SetNextItemWidth(80.0f); ImGui::DragFloat("##a", &d.stats[k].amount, 0.5f, -10000.0f, 10000.0f, "%+.0f");
                        ImGui::SameLine(); if (ImGui::SmallButton(ICON_XMARK)) rm = (int)k;
                        ImGui::PopID();
                    }
                    if (rm >= 0) d.stats.erase(d.stats.begin() + rm);
                    if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add a stat change")).c_str())) d.stats.push_back({"Health", 20.0f});
                    ImGui::PopID();
                    ImGui::Checkbox(T("Its own abilities while in it"), &d.replaceAbilities);
                    if (d.replaceAbilities) {
                        std::string list;
                        for (auto& a : d.abilities) list += (list.empty() ? "" : ", ") + a.name;
                        ImGui::TextDisabled("%s", list.empty() ? T("(none)") : list.c_str());
                        if (ImGui::SmallButton(T("Copy the Abilities section into it")))
                            if (auto* ab = e.TryGet<AbilitiesComponent>()) d.abilities = ab->list;
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Set the abilities up in the Abilities section, copy them here, then put the normal ones back."));
                    }
                    ImGui::TreePop();
                }
                ImGui::EndChild();
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            if (remove >= 0) { f->forms.erase(f->forms.begin() + remove); Snapshot(); }
            if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add form")).c_str())) ImGui::OpenPopup("##fpreset");
            if (ImGui::BeginPopup("##fpreset")) {
                for (auto& p : FormPresets()) if (ImGui::MenuItem(T(p.name))) { f->forms.push_back(p.make()); Snapshot(); }
                ImGui::Separator();
                if (ImGui::MenuItem(T("Your own"))) { f->forms.push_back(Form("Form", "T", "", 1.0f, 1.0f)); Snapshot(); }
                ImGui::EndPopup();
            }
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove forms")).c_str())) { e.Remove<FormsComponent>(); Snapshot(); }
        }
    }
}

// ============================================================ Game data: Growth ===
void Editor::GameDataGrowth() {
    Scene& s = *m_scene;
    Note(T("Kinds of growth: the stages something goes through (crops, trees, eggs, buildings), how long each takes, and what harvesting gives. Farm fields plant them from their seed item."));
    static int sel = 0;
    int remove = -1;
    for (size_t i = 0; i < s.growthDefs.size(); ++i) {
        auto& d = s.growthDefs[i];
        ImGui::PushID((int)i);
        if (ImGui::CollapsingHeader((d.name + "   (" + std::to_string(d.stages.size()) + " " + T("stages") + ")###g").c_str())) {
            ImGui::PushItemWidth(-150.0f);
            TextField(T("Name"), d.name);
            ImGui::Checkbox(T("Grows with time (seconds)"), &d.byTime);
            ImGui::DragFloat(d.byTime ? T("Seconds per stage") : T("Days per stage"), &d.perStage, 0.05f, 0.05f, 1000.0f, "%.2f");
            ImGui::Checkbox(T("Needs water"), &d.needsWater);
            if (s.calendar.enabled) {
                ImGui::TextDisabled("%s", T("Grows in:"));
                for (auto& season : s.calendar.seasons) {
                    ImGui::SameLine();
                    bool on = d.seasons.empty() || std::find(d.seasons.begin(), d.seasons.end(), season) != d.seasons.end();
                    if (ImGui::Checkbox(season.c_str(), &on)) {
                        if (d.seasons.empty()) d.seasons = s.calendar.seasons;
                        if (on) d.seasons.push_back(season);
                        else d.seasons.erase(std::remove(d.seasons.begin(), d.seasons.end(), season), d.seasons.end());
                        if (d.seasons.size() >= s.calendar.seasons.size()) d.seasons.clear();
                    }
                }
            }
            ItemPick(T("Seed (plants it)"), d.seed, s);
            ItemPick(T("Harvest gives"), d.harvest, s);
            ImGui::DragInt(T("How many"), &d.harvestCount, 0.1f, 0, 99);
            int regrow = d.regrowTo + 1;
            if (ImGui::SliderInt(T("Then back to stage"), &regrow, 0, (int)d.stages.size(), regrow == 0 ? T("gone") : "%d")) d.regrowTo = regrow - 1;
            ImGui::PopItemWidth();
            ImGui::TextDisabled("%s", T("Stages (the last one is ripe):"));
            int rm = -1;
            for (size_t k = 0; k < d.stages.size(); ++k) {
                auto& st = d.stages[k];
                ImGui::PushID((int)k);
                ImGui::Text("%d", (int)k + 1);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(140.0f);
                TextField("##m", st.mesh, T("model (empty = keep)"));
                ImGui::SameLine();
                ImGui::SetNextItemWidth(70.0f);
                ImGui::DragFloat("##s", &st.scale, 0.01f, 0.05f, 10.0f, "x%.2f");
                ImGui::SameLine();
                ImGui::Checkbox("##t", &st.tint);
                if (st.tint) { ImGui::SameLine(); ImGui::ColorEdit4("##c", glm::value_ptr(st.color), ImGuiColorEditFlags_NoInputs); }
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_XMARK)) rm = (int)k;
                ImGui::PopID();
            }
            if (rm >= 0) d.stages.erase(d.stages.begin() + rm);
            if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add stage")).c_str())) d.stages.push_back(d.stages.empty() ? GrowthStage() : d.stages.back());
            ImGui::SameLine();
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Delete")).c_str())) remove = (int)i;
        }
        ImGui::PopID();
    }
    if (remove >= 0) s.growthDefs.erase(s.growthDefs.begin() + remove);
    (void)sel;
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("New kind")).c_str())) {
        GrowthDef d;
        d.name = "Plant " + std::to_string(s.growthDefs.size() + 1);
        d.stages = {Stage("", 0.3f), Stage("", 0.65f), Stage("", 1.0f)};
        s.growthDefs.push_back(d);
    }
    ImGui::SameLine();
    if (ImGui::Button((std::string(ICON_LAYER_GROUP "  ") + T("From a preset...")).c_str())) ImGui::OpenPopup("##gpreset");
    if (ImGui::BeginPopup("##gpreset")) {
        for (auto& p : GrowthPresets())
            if (ImGui::MenuItem(T(p.name)))
                for (auto& d : p.make()) if (!s.FindGrowth(d.name)) s.growthDefs.push_back(d);
        ImGui::EndPopup();
    }
}

// ============================================================ Game data: HUD ===
void Editor::GameDataHud() {
    Scene& s = *m_scene;
    auto& els = s.hud.elements;
    Note(T("Your own pieces on the game screen: text with values in it, bars for stats, pictures and panels. Values: {score} {money} {level} {xp} {day} {season} {time} {stat:Mana} {max:Mana} {item:Apple} {flag:name} {form} {lives}."));
    static int sel = -1;
    // preview: the game screen, scaled to the panel
    float w = ImGui::GetContentRegionAvail().x, h = w * 9.0f / 16.0f;
    ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilledMultiColor(a, {a.x + w, a.y + h}, IM_COL32(70, 100, 130, 255), IM_COL32(70, 100, 130, 255), IM_COL32(60, 80, 60, 255), IM_COL32(60, 80, 60, 255));
    dl->PushClipRect(a, {a.x + w, a.y + h}, true);
    std::vector<std::pair<ImVec2, ImVec2>> rects;
    ui::DrawHudElements(s, dl, ui::GameFont(s.hud.font, m_fontHudText), ui::GameFont(s.hud.titleFont, m_fontHudTitle), a, {w, h}, sel, &rects);
    dl->PopClipRect();
    // click a piece to pick it, drag it to move it (3.6)
    ImGui::InvisibleButton("##hudpreview", {w, h});
    bool picked = false;
    if (ImGui::IsItemActivated()) {
        ImVec2 m = ImGui::GetIO().MousePos;
        sel = -1;
        picked = true;
        for (int i = (int)rects.size() - 1; i >= 0; --i) {
            auto [r0, r1] = rects[i];
            if (r1.x - r0.x < 1.0f) continue;
            if (m.x >= r0.x - 6 && m.x <= r1.x + 6 && m.y >= r0.y - 6 && m.y <= r1.y + 6) { sel = i; break; }
        }
    }
    if (ImGui::IsItemActive() && sel >= 0 && sel < (int)els.size()) {
        ImVec2 d = ImGui::GetIO().MouseDelta;
        float k = std::max(std::min(w / 1600.0f, h / 900.0f), 0.3f);   // the preview's scale (as DrawHudElements)
        auto& el = els[sel];
        int ax = el.anchor % 3, ay = el.anchor / 3;
        el.offset.x += (ax == 2 ? -d.x : d.x) / k;
        el.offset.y += (ay == 2 ? -d.y : d.y) / k;
        if (ImGui::GetIO().KeyShift) el.offset = glm::round(el.offset / 10.0f) * 10.0f;   // Shift: steps of 10
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Click a piece to pick it, drag it to move it (Shift: steps of 10)."));
    int remove = -1;
    for (size_t i = 0; i < els.size(); ++i) {
        auto& el = els[i];
        ImGui::PushID((int)i);
        const char* types[] = {"Text", "Bar", "Picture", "Panel"};
        std::string head = std::string(T(types[std::clamp(el.type, 0, 3)])) + ":  " + (el.type == 2 ? el.image : el.type == 3 ? "" : el.text);
        if (picked) ImGui::SetNextItemOpen(sel == (int)i);   // picked on the preview: open its settings, close the others
        bool open = ImGui::CollapsingHeader((head + "###el").c_str());
        if (ImGui::IsItemClicked()) sel = (int)i;
        if (open) {
            ImGui::PushItemWidth(-150.0f);
            ComboT(T("Kind"), &el.type, {"Text", "Bar", "Picture", "Panel"});
            if (el.type == 0 || el.type == 1) TextField(T("Text"), el.text, "Gold: {score}");
            if (el.type == 1) TextField(T("Stat"), el.stat, T("Health, Mana... or Object/Stat"));
            if (el.type == 2) TextField(T("Image"), el.image, "textures/...");
            ImGui::PopItemWidth();
            ImGui::TextDisabled("%s", T("Where:"));
            const char* where[] = {"Top left", "Top", "Top right", "Left", "Middle", "Right", "Bottom left", "Bottom", "Bottom right"};
            for (int k = 0; k < 9; ++k) {
                if (k % 3) ImGui::SameLine();
                ImGui::PushID(k);
                bool on = el.anchor == k;
                if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_ButtonActive]);
                if (ImGui::Button(on ? ICON_CIRCLE_DOT : ICON_CIRCLE, {30, 22})) el.anchor = k;
                if (on) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(where[k]));
                ImGui::PopID();
            }
            ImGui::PushItemWidth(-150.0f);
            ImGui::DragFloat2(T("Away from the edge"), glm::value_ptr(el.offset), 1.0f, -1600.0f, 1600.0f, "%.0f");
            if (el.type != 0) ImGui::DragFloat2(T("Size"), glm::value_ptr(el.size), 1.0f, 4.0f, 1600.0f, "%.0f");
            if (el.type != 2) ImGui::SliderFloat(T("Text size"), &el.fontSize, 10.0f, 90.0f, "%.0f");
            ImGui::ColorEdit4(T("Colour"), glm::value_ptr(el.color), ImGuiColorEditFlags_NoInputs);
            ImGui::SameLine();
            ImGui::ColorEdit4(T("Background"), glm::value_ptr(el.back), ImGuiColorEditFlags_NoInputs);
            TextField(T("Only while flag"), el.showIf, T("empty = always"));
            ImGui::PopItemWidth();
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Delete")).c_str())) remove = (int)i;
        }
        ImGui::PopID();
    }
    if (remove >= 0) { els.erase(els.begin() + remove); sel = -1; }
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add to the screen")).c_str())) ImGui::OpenPopup("##hpreset");
    if (ImGui::BeginPopup("##hpreset")) {
        using El = Scene::HudSettings::Element;
        auto add = [&](El el) { els.push_back(el); sel = (int)els.size() - 1; };
        if (ImGui::MenuItem(T("Gold counter"))) { El el; el.text = "Gold  {money}"; el.anchor = 2; el.offset = {30, 90}; add(el); }
        if (ImGui::MenuItem(T("Mana bar"))) {
            El el; el.type = 1; el.stat = "Mana"; el.text = "Mana {stat:Mana}/{max:Mana}"; el.anchor = 6; el.offset = {40, 120}; el.size = {300, 22};
            el.color = {0.35f, 0.55f, 1.0f, 1.0f}; el.fontSize = 17; add(el);
        }
        if (ImGui::MenuItem(T("Day and time"))) { El el; el.text = "Day {day}  {time}"; el.anchor = 1; el.offset = {0, 70}; el.fontSize = 24; add(el); }
        if (ImGui::MenuItem(T("Level"))) { El el; el.text = "Level {level}   {xp} XP"; el.anchor = 0; el.offset = {30, 160}; add(el); }
        if (ImGui::MenuItem(T("Item counter"))) { El el; el.text = "Apples x{item:Apple}"; el.anchor = 8; el.offset = {30, 200}; add(el); }
        ImGui::Separator();
        if (ImGui::MenuItem(T("Text"))) add(El());
        if (ImGui::MenuItem(T("Bar"))) { El el; el.type = 1; el.text = ""; add(el); }
        if (ImGui::MenuItem(T("Picture"))) { El el; el.type = 2; el.size = {96, 96}; el.color = glm::vec4(1.0f); add(el); }
        if (ImGui::MenuItem(T("Panel"))) { El el; el.type = 3; el.size = {300, 140}; el.color = {1, 1, 1, 0.3f}; add(el); }
        ImGui::EndPopup();
    }
}

}   // namespace editor
