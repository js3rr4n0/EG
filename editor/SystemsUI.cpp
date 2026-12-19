// Editors for the building blocks of 3.3 (Systems.h): stats, interactions, inventories and shops on objects (Details), and
// the game-wide item list and calendar (Game data window).
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <functional>

namespace editor {

// Greyed help text that wraps to the panel width (the right dock is narrow).
static void Note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}
namespace {

// ------------------------------------------------------------------ presets ---
struct StatPreset { const char* name; float perSecond; glm::vec3 color; };
const StatPreset kStatPresets[] = {
    {"Health", 0.0f, {0.9f, 0.25f, 0.25f}}, {"Hunger", -0.385f, {0.95f, 0.65f, 0.3f}}, {"Energy", -0.24f, {0.45f, 0.7f, 1.0f}},
    {"Fun", -0.42f, {0.95f, 0.5f, 0.85f}},  {"Social", -0.3f, {0.5f, 0.9f, 0.5f}},     {"Hygiene", -0.21f, {0.4f, 0.85f, 0.9f}},
    {"Bladder", -0.4f, {0.95f, 0.88f, 0.4f}}, {"Mana", 2.0f, {0.4f, 0.5f, 1.0f}},       {"Stamina", 8.0f, {0.5f, 0.95f, 0.4f}},
    {"Thirst", -0.5f, {0.3f, 0.6f, 1.0f}},  {"Warmth", -0.2f, {1.0f, 0.55f, 0.25f}},   {"Oxygen", 0.0f, {0.75f, 0.95f, 1.0f}},
};
// the stat names above, for tools/make_lang.py
[[maybe_unused]] const char* kStatNames[] = {"Health", "Hunger", "Energy", "Fun", "Social", "Hygiene", "Bladder", "Mana", "Stamina", "Thirst",
                                             "Warmth", "Oxygen"};

InteractionDef Act(const char* name, std::initializer_list<StatChange> stats, float secs, int cost = 0, const char* anim = "Idle") {
    InteractionDef d;
    d.name = name;
    d.stats = stats;
    d.duration = secs;
    d.cost = cost;
    d.anim = anim;
    return d;
}
RuleStep Step(RuleAction a, float value = 1.0f, const char* text = "", const char* target = "") {
    RuleStep s;
    s.action = a;
    s.value = value;
    s.text = text;
    s.target = target;
    return s;
}

struct InteractionPreset { const char* name; std::function<std::vector<InteractionDef>()> make; float spot; bool holds; };
const std::vector<InteractionPreset>& Presets() {
    static std::vector<InteractionPreset> p = {
        {"Fridge", [] { return std::vector<InteractionDef>{Act("Grab a snack", {{"Hunger", 30}}, 4, 3), Act("Have a quick meal", {{"Hunger", 65}}, 8, 8)}; }, 0.45f, false},
        {"Stove", [] {
             auto a = Act("Cook dinner", {{"Hunger", 100}, {"Fun", 10}}, 12, 12, "Cast"); a.particles = "Smoke";
             auto b = Act("Make breakfast", {{"Hunger", 60}}, 7, 5, "Cast"); b.particles = "Smoke";
             return std::vector<InteractionDef>{a, b}; }, 0.45f, false},
        {"Bed", [] {
             auto sleep = Act("Sleep until morning", {{"Energy", 100}}, 3); sleep.pose = 1; sleep.playerOnly = true;
             sleep.effects.push_back(Step(RuleAction::SleepUntil, 6.0f));
             auto ai = Act("Sleep", {{"Energy", 100}}, 20); ai.pose = 1; ai.aiOnly = true;
             auto nap = Act("Take a nap", {{"Energy", 35}}, 6); nap.pose = 1;
             return std::vector<InteractionDef>{sleep, ai, nap}; }, 0.45f, false},
        {"Sofa", [] { auto n = Act("Nap on the sofa", {{"Energy", 30}}, 8); n.pose = 1;
             return std::vector<InteractionDef>{Act("Sit and relax", {{"Energy", 15}, {"Fun", 20}}, 6), n}; }, 0.45f, false},
        {"Chair", [] { return std::vector<InteractionDef>{Act("Sit down", {{"Energy", 8}}, 4)}; }, 0.3f, false},
        {"TV", [] { return std::vector<InteractionDef>{Act("Watch TV", {{"Fun", 55}, {"Energy", -5}}, 8), Act("Watch the news", {{"Fun", 25}, {"Social", 5}}, 6)}; }, 1.6f, false},
        {"Shower", [] { auto a = Act("Take a shower", {{"Hygiene", 100}}, 7); a.particles = "Splash"; return std::vector<InteractionDef>{a}; }, -0.5f, false},
        {"Toilet", [] { return std::vector<InteractionDef>{Act("Use the toilet", {{"Bladder", 100}}, 4)}; }, 0.45f, false},
        {"Computer", [] {
             auto work = Act("Work from home", {{"Fun", -15}, {"Energy", -12}}, 10, 0, "Strike"); work.playerOnly = true;
             work.effects.push_back(Step(RuleAction::AddScore, 60));
             return std::vector<InteractionDef>{Act("Play games", {{"Fun", 50}, {"Energy", -5}}, 8), work, Act("Chat online", {{"Social", 35}, {"Fun", 10}}, 6)}; }, 0.45f, false},
        {"Bookshelf", [] { return std::vector<InteractionDef>{Act("Read a book", {{"Fun", 35}}, 8)}; }, 0.45f, false},
        {"Plant", [] { return std::vector<InteractionDef>{Act("Water the plant", {{"Fun", 5}}, 2.5f, 0, "Cast")}; }, 0.45f, false},
        {"Sink", [] { return std::vector<InteractionDef>{Act("Wash your hands", {{"Hygiene", 30}}, 3)}; }, 0.45f, false},
        {"Exercise", [] { return std::vector<InteractionDef>{Act("Work out", {{"Energy", -25}, {"Fun", 15}, {"Hygiene", -20}}, 8, 0, "Attack1")}; }, 0.45f, false},
        {"Person", [] {
             std::vector<InteractionDef> v = {Act("Chat", {{"Social", 45}, {"Fun", 10}}, 6, 0, "Cast"), Act("Tell a joke", {{"Fun", 35}, {"Social", 25}}, 5, 0, "Cast"),
                                              Act("Hug", {{"Social", 35}}, 3), Act("Talk about life", {{"Social", 60}, {"Energy", -5}}, 9, 0, "Cast")};
             for (auto& d : v) d.objectStats = d.stats;   // both enjoy it
             return v; }, 0.6f, true},
        {"Shop counter", [] { auto a = Act("Shop", {}, 0); a.effects.push_back(Step(RuleAction::OpenShop)); return std::vector<InteractionDef>{a}; }, 0.6f, false},
        {"Sleep spot", [] { auto a = Act("Sleep until morning", {{"Energy", 100}}, 2); a.playerOnly = true;
             a.effects.push_back(Step(RuleAction::SleepUntil, 6.0f)); return std::vector<InteractionDef>{a}; }, 0.6f, false},
        {"Lever", [] { auto a = Act("Pull the lever", {}, 0); a.effects.push_back(Step(RuleAction::SetFlag, 1, "lever_pulled"));
             return std::vector<InteractionDef>{a}; }, 0.45f, false},
    };
    return p;
}
// the preset texts, for tools/make_lang.py
[[maybe_unused]] const char* kPresetTexts[] = {"Fridge", "Stove", "Bed", "Sofa", "Chair", "TV", "Shower", "Toilet", "Computer", "Bookshelf", "Plant",
    "Sink", "Exercise", "Person", "Shop counter", "Sleep spot", "Lever", "Grab a snack", "Have a quick meal", "Cook dinner", "Make breakfast",
    "Sleep until morning", "Sleep", "Take a nap", "Nap on the sofa", "Sit and relax", "Sit down", "Watch TV", "Watch the news", "Take a shower",
    "Use the toilet", "Work from home", "Play games", "Chat online", "Read a book", "Water the plant", "Wash your hands", "Work out", "Chat",
    "Tell a joke", "Hug", "Talk about life", "Shop", "Pull the lever"};

bool ChangesEditor(const char* id, std::vector<StatChange>& v, const char* addLabel) {
    bool changed = false;
    ImGui::PushID(id);
    int remove = -1;
    for (size_t i = 0; i < v.size(); ++i) {
        ImGui::PushID((int)i);
        ImGui::SetNextItemWidth(120.0f);
        changed |= TextField("##s", v[i].stat, "Hunger");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        changed |= ImGui::DragFloat("##a", &v[i].amount, 0.5f, -10000.0f, 10000.0f, "%+.0f");
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
        ImGui::PopID();
    }
    if (remove >= 0) { v.erase(v.begin() + remove); changed = true; }
    if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T(addLabel)).c_str())) { v.push_back({"Energy", 20.0f}); changed = true; }
    ImGui::PopID();
    return changed;
}

bool ItemCombo(const char* label, std::string& value, const Scene& s) {
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? T("(none)") : value.c_str())) {
        if (ImGui::Selectable(T("(none)"), value.empty())) { value.clear(); changed = true; }
        for (auto& d : s.itemDefs) if (ImGui::Selectable(d.name.c_str(), d.name == value)) { value = d.name; changed = true; }
        if (s.itemDefs.empty()) Note(T("Make items in the Game data window."));
        ImGui::EndCombo();
    }
    return changed;
}

}   // namespace

// ============================================================ Details ===
void Editor::DetailsSystems(Entity e) {
    Scene& s = *m_scene;
    // ---------------------------------------------------------------- stats
    if (auto* sc = e.TryGet<StatsComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_HEART_PULSE "  ") + T("Stats") + "###stats").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Values like hunger, energy or mana that change with time. Rules, items and actions change them."));
        if (open) {
            int remove = -1;
            if (ImGui::BeginTable("##stats", 6, ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn(T("Name"), 0, 1.4f);
                ImGui::TableSetupColumn(T("Now"), 0, 0.8f);
                ImGui::TableSetupColumn(T("Max"), 0, 0.8f);
                ImGui::TableSetupColumn(T("Per second"), 0, 0.9f);
                ImGui::TableSetupColumn(T("HUD"), 0, 0.5f);
                ImGui::TableSetupColumn("", 0, 0.3f);
                ImGui::TableHeadersRow();
                for (size_t i = 0; i < sc->stats.size(); ++i) {
                    auto& st = sc->stats[i];
                    ImGui::PushID((int)i);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::ColorEdit3("##c", glm::value_ptr(st.color), ImGuiColorEditFlags_NoInputs);
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(-1);
                    TextField("##n", st.name);
                    ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ImGui::DragFloat("##v", &st.value, 0.5f, st.min, st.max, "%.0f");
                    ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ImGui::DragFloat("##m", &st.max, 0.5f, st.min + 1.0f, 100000.0f, "%.0f");
                    ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ImGui::DragFloat("##r", &st.perSecond, 0.01f, -1000.0f, 1000.0f, "%+.2f");
                    ImGui::TableNextColumn(); ImGui::Checkbox("##h", &st.hud);
                    ImGui::TableNextColumn(); if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (remove >= 0) { sc->stats.erase(sc->stats.begin() + remove); Snapshot(); }
            if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add stat")).c_str())) ImGui::OpenPopup("##addstat");
            if (ImGui::BeginPopup("##addstat")) {
                for (auto& p : kStatPresets)
                    if (ImGui::MenuItem(T(p.name))) { sc->stats.push_back({p.name, 100.0f, 0.0f, 100.0f, p.perSecond, p.color}); Snapshot(); }
                ImGui::Separator();
                if (ImGui::MenuItem(T("All six needs of a life sim"))) {
                    for (int k = 1; k <= 6; ++k) sc->stats.push_back({kStatPresets[k].name, 80.0f, 0.0f, 100.0f, kStatPresets[k].perSecond, kStatPresets[k].color});
                    sc->showMood = true;
                    Snapshot();
                }
                if (ImGui::MenuItem(T("Your own"))) { sc->stats.push_back({"Stat", 100.0f, 0.0f, 100.0f, 0.0f}); Snapshot(); }
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            ImGui::Checkbox(T("Mood on the HUD"), &sc->showMood);
            Note(T("\"Health\" uses the Health of the object, the player's \"Money\" is the score."));
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove stats")).c_str())) { e.Remove<StatsComponent>(); Snapshot(); }
        }
    }
    // ---------------------------------------------------------------- interactions
    if (auto* ic = e.TryGet<InteractableComponent>()) {
        bool open = ImGui::CollapsingHeader((std::string(ICON_HAND_POINTER "  ") + T("Interactions") + "###interact").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("What the player (E or click) and computer characters can do with it: eat, sleep, buy, talk, pull..."));
        if (open) {
            ImGui::PushItemWidth(-140.0f);
            TextField(T("Name shown"), ic->name, T("empty = the object's name"));
            ImGui::SliderFloat(T("Reach (E)"), &ic->range, 0.5f, 10.0f, "%.1f m");
            ImGui::SliderFloat(T("Stand distance"), &ic->spot, -1.0f, 3.0f, "%.2f m");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Characters that walk to it stand this far in front of its -Z side."));
            ImGui::Checkbox(T("One at a time"), &ic->oneAtATime);
            ImGui::SameLine();
            ImGui::Checkbox(T("Faces whoever uses it"), &ic->holdsUser);
            ImGui::PopItemWidth();
            int remove = -1;
            for (size_t i = 0; i < ic->actions.size(); ++i) {
                auto& d = ic->actions[i];
                ImGui::PushID((int)i);
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.13f, 0.15f, 0.18f, 1.0f));
                ImGui::BeginChild("##act", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
                bool node = ImGui::TreeNodeEx("##n", ImGuiTreeNodeFlags_DefaultOpen * (ic->actions.size() < 3), "%s", d.name.c_str());
                ImGui::SameLine(ImGui::GetContentRegionAvail().x - 4);
                if (ImGui::SmallButton(ICON_TRASH)) remove = (int)i;
                if (node) {
                    ImGui::PushItemWidth(-140.0f);
                    TextField(T("Name"), d.name);
                    ImGui::DragFloat(T("Takes (seconds)"), &d.duration, 0.1f, 0.0f, 600.0f, d.duration > 0.0f ? "%.1f s" : T("at once"));
                    ImGui::DragInt(T("Costs (money)"), &d.cost, 0.2f, 0, 100000);
                    ItemCombo(T("Needs item"), d.needsItem, s);
                    if (!d.needsItem.empty()) { ImGui::SameLine(); ImGui::Checkbox(T("uses it up"), &d.takesItem); }
                    const char* poses[] = {"Stand facing it", "Lie on it"};
                    int pose = std::clamp(d.pose, 0, 1);
                    if (ImGui::BeginCombo(T("Pose"), T(poses[pose]))) {
                        for (int k = 0; k < 2; ++k) if (ImGui::Selectable(T(poses[k]), k == pose)) d.pose = k;
                        ImGui::EndCombo();
                    }
                    TextField(T("Animation"), d.anim, "Idle, Cast, Strike...");
                    if (ImGui::BeginCombo(T("Effect while doing it"), d.particles.empty() ? T("(none)") : d.particles.c_str())) {
                        if (ImGui::Selectable(T("(none)"), d.particles.empty())) d.particles.clear();
                        for (auto& p : ParticlePresets()) if (ImGui::Selectable(p.c_str(), p == d.particles)) d.particles = p;
                        ImGui::EndCombo();
                    }
                    TextField(T("Sound while doing it"), d.sound, "sounds/dig_1.ogg; sounds/dig_2.ogg");
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Plays again and again while it lasts (digging, sawing, stirring). Several files separated by ; = one of them each time."));
                    ImGui::Checkbox(T("Only the player"), &d.playerOnly);
                    ImGui::SameLine();
                    ImGui::Checkbox(T("Only computer characters"), &d.aiOnly);
                    ImGui::PopItemWidth();
                    Note(T("Changes the user's stats (spread over the time it takes):"));
                    ChangesEditor("##st", d.stats, "Add a stat change");
                    Note(T("Changes this object's stats (people being talked to, plants being watered):"));
                    ChangesEditor("##os", d.objectStats, "Add a stat change");
                    Note(T("Only when:"));
                    int removeCond = -1;
                    for (size_t c = 0; c < d.when.size(); ++c) {
                        ImGui::PushID((int)c);
                        ConditionEditor("##c", d.when[c], s);
                        ImGui::SameLine();
                        if (ImGui::SmallButton(ICON_XMARK)) removeCond = (int)c;
                        ImGui::PopID();
                    }
                    if (removeCond >= 0) d.when.erase(d.when.begin() + removeCond);
                    if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add a condition")).c_str())) d.when.push_back({});
                    Note(T("When it is done (Whatever touched it = the user):"));
                    StepsEditor("##fx", d.effects);
                    ImGui::TreePop();
                }
                ImGui::EndChild();
                ImGui::PopStyleColor();
                ImGui::PopID();
            }
            if (remove >= 0) { ic->actions.erase(ic->actions.begin() + remove); Snapshot(); }
            if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add action")).c_str())) { ic->actions.push_back(Act("Use", {}, 2)); Snapshot(); }
            ImGui::SameLine();
            if (ImGui::Button((std::string(ICON_LAYER_GROUP "  ") + T("From a preset...")).c_str())) ImGui::OpenPopup("##ipreset");
            if (ImGui::BeginPopup("##ipreset")) {
                for (auto& p : Presets())
                    if (ImGui::MenuItem(T(p.name))) {
                        for (auto& d : p.make()) ic->actions.push_back(d);
                        ic->spot = p.spot;
                        ic->holdsUser = p.holds;
                        Snapshot();
                    }
                ImGui::EndPopup();
            }
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove interactions")).c_str())) { e.Remove<InteractableComponent>(); Snapshot(); }
        }
    }
    // ---------------------------------------------------------------- inventory
    if (auto* inv = e.TryGet<InventoryComponent>()) {
        if (ImGui::CollapsingHeader((std::string(ICON_BOX_OPEN "  ") + T("Inventory") + "###inv").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            int remove = -1;
            for (size_t i = 0; i < inv->items.size(); ++i) {
                ImGui::PushID((int)i);
                ImGui::SetNextItemWidth(160.0f);
                ItemCombo("##it", inv->items[i].item, s);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(70.0f);
                ImGui::DragInt("##n", &inv->items[i].count, 0.2f, 1, 9999);
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
                ImGui::PopID();
            }
            if (remove >= 0) inv->items.erase(inv->items.begin() + remove);
            if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add item")).c_str())) inv->items.push_back({s.itemDefs.empty() ? "Item" : s.itemDefs[0].name, 1});
            ImGui::SetNextItemWidth(120.0f);
            ImGui::DragInt(T("Money"), &inv->money, 0.5f, 0, 1000000);
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove inventory")).c_str())) { e.Remove<InventoryComponent>(); Snapshot(); }
        }
    }
    // ---------------------------------------------------------------- shop
    if (auto* shop = e.TryGet<ShopComponent>()) {
        if (ImGui::CollapsingHeader((std::string(ICON_STORE "  ") + T("Shop") + "###shop").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::PushItemWidth(-140.0f);
            TextField(T("Shop name"), shop->name);
            Note(T("Sells (prices come from the item list):"));
            int remove = -1;
            for (size_t i = 0; i < shop->sells.size(); ++i) {
                ImGui::PushID((int)i);
                ItemCombo("##sell", shop->sells[i], s);
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
                ImGui::PopID();
            }
            if (remove >= 0) shop->sells.erase(shop->sells.begin() + remove);
            if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Sell another item")).c_str())) shop->sells.push_back(s.itemDefs.empty() ? "" : s.itemDefs[0].name);
            ImGui::Checkbox(T("Buys anything with a price"), &shop->buysEverything);
            ImGui::SliderInt(T("Pays (percent of the price)"), &shop->sellPercent, 0, 200, "%d %%");
            ImGui::Checkbox(T("Limited stock (its Inventory)"), &shop->limitedStock);
            if (shop->limitedStock && !e.Has<InventoryComponent>()) { ImGui::SameLine(); if (ImGui::SmallButton(T("Add inventory"))) e.Add<InventoryComponent>(); }
            ImGui::PopItemWidth();
            if (!e.Has<InteractableComponent>() && !e.Has<RulesComponent>()) {
                ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", T("Nothing opens it yet."));
                ImGui::SameLine();
                if (ImGui::SmallButton(T("Open it with E"))) {
                    auto& ic = e.Add<InteractableComponent>();
                    for (auto& p : Presets()) if (std::string(p.name) == "Shop counter") ic.actions = p.make();
                    Snapshot();
                }
            }
            if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove shop")).c_str())) { e.Remove<ShopComponent>(); Snapshot(); }
        }
    }
}

// ======================================================== Game data window ===
// self-test: --game-data-tab picks a tab once (screenshots)
static ImGuiTabItemFlags TabFlagFor(std::string& wanted, const char* name) {
    if (wanted != name) return 0;
    wanted.clear();
    return ImGuiTabItemFlags_SetSelected;
}

void Editor::DrawGameData() {
    auto TabFlag = [&](const char* name) { return TabFlagFor(autoGameDataTab, name); };
    if (!ImGui::Begin(WinName("Game data").c_str(), nullptr, ImGuiWindowFlags_NoFocusOnAppearing)) { ImGui::End(); return; }
    Scene& s = *m_scene;
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", T("Things the whole game shares: items, teams and damage types, kinds of growth, your HUD pieces, the calendar and translations."));
    ImGui::PopStyleColor();
    if (ImGui::BeginTabBar("##gamedata")) {
        if (ImGui::BeginTabItem((std::string(ICON_BOX_OPEN "  ") + T("Items")).c_str(), nullptr, TabFlag("Items"))) {
            static int sel = 0;
            sel = std::min(sel, (int)s.itemDefs.size() - 1);
            ImGui::BeginChild("##ilist", {0, 190}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY);   // list on top, editor below: the panel is narrow
            for (int i = 0; i < (int)s.itemDefs.size(); ++i) {
                auto& d = s.itemDefs[i];
                ImGui::ColorButton(("##c" + std::to_string(i)).c_str(), ImVec4(d.color.r, d.color.g, d.color.b, 1), ImGuiColorEditFlags_NoTooltip, {12, 12});
                ImGui::SameLine();
                if (ImGui::Selectable((d.name + "##" + std::to_string(i)).c_str(), sel == i)) sel = i;
            }
            ImGui::EndChild();
            float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
            if (ImGui::Button((std::string(ICON_PLUS "  ") + T("New item")).c_str(), {half, 0})) {
                ItemDef d;
                d.name = "Item " + std::to_string(s.itemDefs.size() + 1);
                s.itemDefs.push_back(d);
                sel = (int)s.itemDefs.size() - 1;
                Snapshot();
            }
            ImGui::SameLine();
            if (ImGui::Button((std::string(ICON_LAYER_GROUP "  ") + T("Common items")).c_str(), {half, 0})) {
                auto add = [&](const char* name, const char* cat, int price, std::initializer_list<StatChange> st, glm::vec3 col) {
                    for (auto& d : s.itemDefs) if (d.name == name) return;
                    ItemDef d;
                    d.name = name; d.category = cat; d.price = price; d.stats = st; d.usable = st.size() > 0; d.color = col;
                    s.itemDefs.push_back(d);
                };
                add("Potion", "Potions", 25, {{"Health", 40}}, {0.9f, 0.2f, 0.3f});
                add("Ether", "Potions", 40, {{"Mana", 30}}, {0.3f, 0.5f, 1.0f});
                add("Apple", "Food", 5, {{"Hunger", 20}}, {0.85f, 0.15f, 0.1f});
                add("Bread", "Food", 8, {{"Hunger", 35}}, {0.85f, 0.65f, 0.35f});
                add("Coffee", "Food", 6, {{"Energy", 25}}, {0.4f, 0.25f, 0.15f});
                add("Gold key", "Keys", 0, {}, {1.0f, 0.85f, 0.3f});
                add("Gem", "Treasure", 100, {}, {0.4f, 0.9f, 1.0f});
                Snapshot();
            }
            ImGui::Separator();
            ImGui::BeginChild("##iedit", {0, 0});
            if (sel >= 0 && sel < (int)s.itemDefs.size()) {
                auto& d = s.itemDefs[sel];
                ImGui::PushItemWidth(-130.0f);
                TextField(T("Name"), d.name);
                TextField(T("Kind"), d.category, "Food, Seeds, Keys, Potions...");
                TextField(T("Description"), d.description, nullptr, true);
                ImGui::DragInt(T("Price"), &d.price, 0.5f, 0, 1000000);
                ImGui::ColorEdit3(T("Colour"), glm::value_ptr(d.color));
                static std::vector<std::string> pics;
                if (pics.empty()) pics = ListAssets("textures", {".png", ".jpg"});
                AssetCombo(T("Picture"), d.icon, pics);
                ImGui::Checkbox(T("Can be used (key I)"), &d.usable);
                if (d.usable) { ImGui::SameLine(); ImGui::Checkbox(T("used up"), &d.consumed); }
                ImGui::PopItemWidth();
                if (d.usable) {
                    Note(T("Using it changes the user's stats:"));
                    ChangesEditor("##ist", d.stats, "Add a stat change");
                    Note(T("And does:"));
                    StepsEditor("##use", d.onUse);
                }
                // equipment (3.8)
                ImGui::SeparatorText(T("Worn"));
                ImGui::PushItemWidth(-130.0f);
                if (ImGui::BeginCombo(T("Slot"), d.slot.empty() ? T("Not worn") : T(d.slot.c_str()))) {
                    if (ImGui::Selectable(T("Not worn"), d.slot.empty())) d.slot.clear();
                    for (const char* n : EquipSlotNames()) if (ImGui::Selectable(T(n), d.slot == n)) d.slot = n;
                    ImGui::EndCombo();
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Things to wear: weapons, shields, helmets, armour, gloves, boots, necklaces, rings. Players put them on in the bag (key I)."));
                if (!d.slot.empty()) {
                    ImGui::DragFloat(T("Damage"), &d.damage, 0.2f, -1000.0f, 1000.0f, "%+.0f");
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Added to every hit of the wearer's abilities"));
                    ImGui::DragFloat(T("Armour"), &d.armor, 0.1f, -1000.0f, 1000.0f, "%.0f");
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Taken off every hit"));
                    float sp = d.speed * 100.0f;
                    if (ImGui::DragFloat(T("Speed"), &sp, 0.5f, -90.0f, 200.0f, "%+.0f%%")) d.speed = sp / 100.0f;
                    StatusCombo(T("Protects from"), d.status, T("(none)"));
                    TextField(T("Shows the part"), d.part, T("a part of the wearer's model: 1H_Sword, Knight_Helmet..."));
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Characters often come with their weapons and hats inside the model. Hide them in the model's Parts; this item shows one while worn."));
                    {
                        static std::vector<std::string> models;
                        if (models.empty()) models = ListAssets("models", {".glb", ".gltf", ".fbx", ".obj"});
                        if (ImGui::BeginCombo(T("Held model"), d.model.empty() ? T("(none)") : d.model.c_str(), ImGuiComboFlags_HeightLarge)) {
                            if (ImGui::Selectable(T("(none)"), d.model.empty())) d.model.clear();
                            for (auto& m : models) if (ImGui::Selectable(m.c_str(), m == d.model)) d.model = m;
                            ImGui::EndCombo();
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("A model the wearer holds while it is worn (a shovel, a torch), on the bone below."));
                    }
                    if (!d.model.empty()) {
                        TextField(T("On the bone"), d.bone, "handslot.r, hand, head...");
                        ImGui::DragFloat3(T("Offset"), glm::value_ptr(d.modelOffset), 0.005f);
                        ImGui::DragFloat3(T("Rotation"), glm::value_ptr(d.modelRotation), 0.5f);
                        ImGui::DragFloat(T("Size"), &d.modelScale, 0.005f, 0.01f, 50.0f);
                    }
                    ImGui::PopItemWidth();
                    Note(T("While worn, the most of these stats goes up:"));
                    ChangesEditor("##bon", d.bonuses, "Add a stat");
                    Note(T("And the wearer can use (a sword's slash, a staff's fireball):"));
                    AbilityList(d.abilities);
                } else ImGui::PopItemWidth();
                ImGui::Spacing();
                if (ImGui::Button((std::string(ICON_CLONE "  ") + T("Copy")).c_str())) {
                    ItemDef c = d;
                    c.name += " 2";
                    s.itemDefs.push_back(c);
                    sel = (int)s.itemDefs.size() - 1;
                    Snapshot();
                }
                ImGui::SameLine();
                if (ImGui::Button((std::string(ICON_TRASH "  ") + T("Delete")).c_str())) { s.itemDefs.erase(s.itemDefs.begin() + sel); Snapshot(); }
            } else Note(T("No items yet. Items have a price, can be used (eat, drink, heal) and are bought and sold in shops."));
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem((std::string(ICON_BOLT "  ") + T("Combat")).c_str(), nullptr, TabFlag("Combat"))) {
            GameDataCombat();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem((std::string(ICON_SEEDLING "  ") + T("Growth")).c_str(), nullptr, TabFlag("Growth"))) {
            GameDataGrowth();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem((std::string(ICON_DISPLAY "  ") + T("HUD")).c_str(), nullptr, TabFlag("HUD"))) {
            GameDataHud();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem((std::string(ICON_CLOCK "  ") + T("Calendar")).c_str(), nullptr, TabFlag("Calendar"))) {
            auto& c = s.calendar;
            ImGui::PushItemWidth(-160.0f);
            ImGui::Checkbox(T("Days and seasons"), &c.enabled);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Shows the day and season on screen; rules can wait for a new day or an hour."));
            ImGui::BeginDisabled(!c.enabled);
            ImGui::SliderInt(T("Days per season"), &c.daysPerSeason, 1, 120);
            int remove = -1;
            for (size_t i = 0; i < c.seasons.size(); ++i) {
                ImGui::PushID((int)i);
                ImGui::SetNextItemWidth(180.0f);
                TextField("##s", c.seasons[i]);
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_XMARK) && c.seasons.size() > 1) remove = (int)i;
                ImGui::PopID();
            }
            if (remove >= 0) c.seasons.erase(c.seasons.begin() + remove);
            if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add season")).c_str())) c.seasons.push_back("Season " + std::to_string(c.seasons.size() + 1));
            ImGui::SliderFloat(T("Wake up at"), &c.wakeUpHour, 0.0f, 23.0f, "%.1f h");
            bool faint = c.passOutHour >= 0.0f;
            if (ImGui::Checkbox(T("The player faints late at night"), &faint)) c.passOutHour = faint ? 2.0f : -1.0f;
            if (faint) {
                ImGui::SliderFloat(T("Faints at"), &c.passOutHour, 0.0f, 23.0f, "%.1f h");
                ImGui::DragInt(T("Money lost"), &c.passOutCost, 0.5f, 0, 100000);
            }
            ImGui::EndDisabled();
            ImGui::PopItemWidth();
            ImGui::Spacing();
            Note(T("Time runs with World > Day length. Rules: \"When a new day starts\", \"When the clock reaches\"; actions: \"Sleep until\", \"Skip time\"."));
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem((std::string(ICON_FLASK "  ") + T("Status effects")).c_str(), nullptr, TabFlag("Status effects"))) {
            GameDataStatus();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem((std::string(ICON_HAMMER "  ") + T("Crafting")).c_str(), nullptr, TabFlag("Crafting"))) {
            GameDataCrafting();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem((std::string(ICON_LANGUAGE "  ") + T("Translations")).c_str(), nullptr, TabFlag("Translations"))) {
            GameDataTranslations();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// ------------------------------------------------------------ status effects (3.8) ---
[[maybe_unused]] const char* kRpgTexts[] = {"Weapon", "Shield", "Head", "Body", "Hands", "Feet", "Neck", "Ring", "Poison", "Burning", "Bleeding",
    "Regeneration", "Slow", "Haste", "Stun", "Frozen", "Weakness", "Strength", "Mana flow", "Has a status effect", "Workbench",
    "Alchemy table", "Forge", "Craft", "Add a stat"};
void Editor::GameDataStatus() {
    Scene& s = *m_scene;
    Note(T("Effects that last a while: poison, burning, slow, haste, stun... Abilities give them to what they hit, items and rules give them, worn items protect from them. The ready-made ones work without adding them; add one here to change it."));
    static int sel = 0;
    sel = std::min(sel, (int)s.statusDefs.size() - 1);
    ImGui::BeginChild("##slist", {0, 150}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY);
    for (int i = 0; i < (int)s.statusDefs.size(); ++i) {
        auto& d = s.statusDefs[i];
        ImGui::ColorButton(("##c" + std::to_string(i)).c_str(), ImVec4(d.color.r, d.color.g, d.color.b, 1), ImGuiColorEditFlags_NoTooltip, {12, 12});
        ImGui::SameLine();
        if (ImGui::Selectable((d.name + "##" + std::to_string(i)).c_str(), sel == i)) sel = i;
    }
    ImGui::EndChild();
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add")).c_str())) ImGui::OpenPopup("##spre");
    if (ImGui::BeginPopup("##spre")) {
        for (auto& p : StatusPresets()) {
            bool have = false;
            for (auto& d : s.statusDefs) have |= d.name == p.name;
            if (ImGui::MenuItem(T(p.name.c_str()), nullptr, false, !have)) { s.statusDefs.push_back(p); sel = (int)s.statusDefs.size() - 1; Snapshot(); }
        }
        ImGui::Separator();
        if (ImGui::MenuItem(T("Your own"))) {
            StatusDef d;
            d.name = "Effect " + std::to_string(s.statusDefs.size() + 1);
            d.damagePerSecond = 0.0f;
            s.statusDefs.push_back(d);
            sel = (int)s.statusDefs.size() - 1;
            Snapshot();
        }
        ImGui::EndPopup();
    }
    if (sel < 0 || sel >= (int)s.statusDefs.size()) return;
    auto& d = s.statusDefs[sel];
    ImGui::Separator();
    ImGui::PushItemWidth(-160.0f);
    TextField(T("Name"), d.name);
    ImGui::ColorEdit3(T("Colour"), glm::value_ptr(d.color));
    ImGui::DragFloat(T("Lasts"), &d.duration, 0.1f, 0.1f, 600.0f, "%.1f s");
    ImGui::DragFloat(T("Damage per second"), &d.damagePerSecond, 0.1f, -1000.0f, 1000.0f, "%.1f");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Negative heals (regeneration)"));
    if (d.damagePerSecond != 0.0f && ImGui::BeginCombo(T("Damage type"), T(d.damageType.c_str()))) {
        for (auto& t : s.combat.damageTypes) if (ImGui::Selectable(T(t.c_str()), t == d.damageType)) d.damageType = t;
        ImGui::EndCombo();
    }
    ImGui::DragFloat(T("Movement"), &d.speed, 0.01f, 0.0f, 5.0f, "x%.2f");
    ImGui::DragFloat(T("Hits it gives"), &d.damageDealt, 0.01f, 0.0f, 10.0f, "x%.2f");
    ImGui::DragFloat(T("Hits it gets"), &d.damageTaken, 0.01f, 0.0f, 10.0f, "x%.2f");
    ImGui::Checkbox(T("Stunned (can't move or attack)"), &d.stun);
    if (ImGui::BeginCombo(T("Effect while it lasts"), d.effect.empty() ? T("(none)") : d.effect.c_str())) {
        if (ImGui::Selectable(T("(none)"), d.effect.empty())) d.effect.clear();
        for (auto& p : ParticlePresets()) if (ImGui::Selectable(p.c_str(), p == d.effect)) d.effect = p;
        ImGui::EndCombo();
    }
    ImGui::PopItemWidth();
    Note(T("Other stats each second:"));
    ChangesEditor("##sps", d.perSecond, "Add a stat change");
    if (ImGui::Button((std::string(ICON_TRASH "  ") + T("Delete")).c_str())) { s.statusDefs.erase(s.statusDefs.begin() + sel); Snapshot(); }
}

// ------------------------------------------------------------ crafting (3.8) ---
void Editor::GameDataCrafting() {
    Scene& s = *m_scene;
    Note(T("Recipes turn items into other items. Without a station they are made from the bag (rule action \"Open crafting\" with no station); with one, only at it: give a workbench an interaction whose effect is \"Open crafting\" with that station."));
    int remove = -1;
    for (size_t i = 0; i < s.recipes.size(); ++i) {
        auto& r = s.recipes[i];
        ImGui::PushID((int)i);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.13f, 0.15f, 0.18f, 1.0f));
        ImGui::BeginChild("##rc", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        ImGui::PushItemWidth(-130.0f);
        ItemCombo(T("Makes"), r.result, s);
        ImGui::DragInt(T("How many"), &r.count, 0.1f, 1, 999);
        TextField(T("Station"), r.station, T("empty = anywhere"));
        TextField(T("Known when flag"), r.needsFlag, T("empty = always"));
        ImGui::PopItemWidth();
        ImGui::TextDisabled("%s", T("Uses:"));
        int rm = -1;
        for (size_t k = 0; k < r.needs.size(); ++k) {
            ImGui::PushID((int)k);
            ImGui::SetNextItemWidth(60.0f);
            ImGui::DragInt("##n", &r.needs[k].count, 0.1f, 1, 999);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - 30.0f));
            ItemCombo("##i", r.needs[k].item, s);
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_XMARK)) rm = (int)k;
            ImGui::PopID();
        }
        if (rm >= 0) r.needs.erase(r.needs.begin() + rm);
        if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add an ingredient")).c_str()))
            r.needs.push_back({s.itemDefs.empty() ? std::string("Item") : s.itemDefs[0].name, 1});
        ImGui::SameLine();
        if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Delete")).c_str())) remove = (int)i;
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    if (remove >= 0) { s.recipes.erase(s.recipes.begin() + remove); Snapshot(); }
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("New recipe")).c_str())) {
        RecipeDef r;
        r.result = s.itemDefs.empty() ? std::string("Item") : s.itemDefs[0].name;
        r.needs.clear();
        s.recipes.push_back(r);
        Snapshot();
    }
}

// ------------------------------------------------------------ translations (3.6) ---
void Editor::GameDataTranslations() {
    Scene& s = *m_scene;
    ImGui::PushItemWidth(-160.0f);
    int start = s.gameLanguage == "es" ? 1 : 0;
    if (ComboT(T("The game starts in"), &start, {"English", "Español"})) { s.gameLanguage = start == 1 ? "es" : "en"; Snapshot(); }
    ImGui::PopItemWidth();
    Note(T("Players can change the language in Settings. The engine's own texts (menus, settings, \"Game saved\", shops...) are already in Spanish; here you translate your texts: item names, conversations, messages, quests, HUD pieces..."));
    auto& table = s.translations["es"];
    if (ImGui::Button((std::string(ICON_MAGNIFYING_GLASS "  ") + T("Find the texts of my game")).c_str())) {
        for (auto& t : s.PlayerTexts()) if (!table.count(t) && !EngineTranslates(t, "es")) table[t] = "";
        Snapshot();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Adds every text a player can read in this game that has no Spanish yet."));
    int done = 0;
    for (auto& [en, es] : table) if (!es.empty()) ++done;
    ImGui::SameLine();
    ImGui::TextDisabled(T("%d of %d translated"), done, (int)table.size());
    static char filter[64] = "";
    static bool onlyMissing = false;
    ImGui::SetNextItemWidth(200.0f);
    ImGui::InputTextWithHint("##trfilter", T("Search"), filter, sizeof(filter));
    ImGui::SameLine();
    ImGui::Checkbox(T("Only untranslated"), &onlyMissing);
    std::string removeKey;
    if (ImGui::BeginTable("##tr", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, {0, 0})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(T("English (as written)"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn(T("Spanish"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("##x", ImGuiTableColumnFlags_WidthFixed, 24.0f);
        ImGui::TableHeadersRow();
        int i = 0;
        std::string f = filter;
        for (auto& c : f) c = (char)std::tolower((unsigned char)c);
        for (auto& [en, es] : table) {
            ++i;
            if (onlyMissing && !es.empty()) continue;
            if (!f.empty()) {
                std::string a = en + " " + es;
                for (auto& c : a) c = (char)std::tolower((unsigned char)c);
                if (a.find(f) == std::string::npos) continue;
            }
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s", en.c_str());
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1.0f);
            TextField("##es", es, T("(not translated: shown in English)"));
            ImGui::TableNextColumn();
            if (ImGui::SmallButton(ICON_XMARK)) removeKey = en;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (!removeKey.empty()) { table.erase(removeKey); Snapshot(); }
    if (table.empty()) Note(T("Nothing to translate yet. Press \"Find the texts of my game\"."));
}

}   // namespace editor
