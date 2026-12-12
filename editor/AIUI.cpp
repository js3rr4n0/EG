// Details section for brains (3.5, AI.h): states, what each one does, "when ... go to" rules, and presets for guards,
// animals, archers, companions, villagers with a daily routine and sims with needs.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"

#include <imgui.h>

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

using A = BrainAction;
using C = BrainCondition;

BrainState S(const char* name, A action, float speed = 2.0f, float radius = 6.0f, const char* target = "") {
    BrainState s;
    s.name = name;
    s.action = (int)action;
    s.speed = speed;
    s.radius = radius;
    s.target = target;
    return s;
}
BrainRule R(C when, int to, float value = 0.0f, const char* arg = "") { return {(int)when, arg, value, to}; }

struct BrainPreset { const char* name; const char* tip; std::function<BrainComponent()> make; };
const std::vector<BrainPreset>& BrainPresets() {
    static std::vector<BrainPreset> p = {
        {"Guard", "Walks around its spot; fights foes it sees; runs away when badly hurt; goes back to its post.", [] {
             BrainComponent b;
             auto watch = S("Watch", A::Wander, 1.4f, 4.0f);
             watch.next = {R(C::SeesFoe, 1)};
             auto fight = S("Fight", A::Fight, 4.2f);
             fight.next = {R(C::HealthBelow, 2, 25.0f), R(C::NoFoe, 3, 4.0f)};
             auto flee = S("Flee", A::Flee, 5.0f);
             flee.next = {R(C::InStateFor, 3, 6.0f)};
             auto back = S("Back to post", A::GoTo, 2.0f);
             back.next = {R(C::SeesFoe, 1), R(C::Arrived, 0)};
             b.states = {watch, fight, flee, back};
             return b; }},
        {"Patrol route", "Walks from Waypoint 1 to Waypoint 2... (objects named Waypoint), fights foes, then goes on.", [] {
             BrainComponent b;
             auto patrol = S("Patrol", A::Patrol, 1.6f, 6.0f, "Waypoint");
             patrol.next = {R(C::SeesFoe, 1)};
             auto fight = S("Fight", A::Fight, 4.2f);
             fight.next = {R(C::NoFoe, 0, 4.0f)};
             b.states = {patrol, fight};
             return b; }},
        {"Shy animal", "Grazes around; runs away when the player comes close or hurts it.", [] {
             BrainComponent b;
             auto graze = S("Graze", A::Wander, 1.0f, 8.0f);
             graze.next = {R(C::PlayerNear, 1, 6.0f), R(C::GetsHit, 1)};
             auto flee = S("Run away", A::Flee, 5.5f);
             flee.next = {R(C::PlayerFar, 0, 14.0f)};
             b.states = {graze, flee};
             return b; }},
        {"Predator", "Roams; hunts foes it sees; gives up after a while; runs when badly hurt.", [] {
             BrainComponent b;
             b.sight = 18.0f;
             auto roam = S("Roam", A::Wander, 1.5f, 10.0f);
             roam.next = {R(C::SeesFoe, 1)};
             auto hunt = S("Hunt", A::Fight, 5.5f);
             hunt.next = {R(C::HealthBelow, 2, 20.0f), R(C::NoFoe, 0, 3.0f)};
             auto flee = S("Flee", A::Flee, 6.0f);
             flee.next = {R(C::InStateFor, 0, 5.0f)};
             b.states = {roam, hunt, flee};
             return b; }},
        {"Archer", "Keeps its distance from foes and shoots (give it a Bow or a gun in Abilities).", [] {
             BrainComponent b;
             b.sight = 22.0f;
             auto watch = S("Watch", A::Wander, 1.2f, 3.0f);
             watch.next = {R(C::SeesFoe, 1)};
             auto shoot = S("Shoot", A::KeepAway, 3.0f, 10.0f);
             shoot.next = {R(C::NoFoe, 0, 4.0f)};
             b.states = {watch, shoot};
             return b; }},
        {"Companion", "Follows the player and fights the foes it sees.", [] {
             BrainComponent b;
             auto follow = S("Follow", A::Follow, 3.5f, 3.0f);
             follow.next = {R(C::SeesFoe, 1)};
             auto fight = S("Fight", A::Fight, 4.5f);
             fight.next = {R(C::NoFoe, 0, 2.0f), R(C::PlayerFar, 0, 15.0f)};
             b.states = {follow, fight};
             return b; }},
        {"Coward", "Walks around; runs from any foe.", [] {
             BrainComponent b;
             auto walk = S("Walk", A::Wander, 1.3f, 6.0f);
             walk.next = {R(C::SeesFoe, 1), R(C::GetsHit, 1)};
             auto flee = S("Run away", A::Flee, 5.0f);
             flee.next = {R(C::NoFoe, 0, 3.0f)};
             b.states = {walk, flee};
             return b; }},
        {"Villager with a day", "Home at night, at Work from 8 to 18, a stroll in the evening (objects named Home and Work).", [] {
             BrainComponent b;
             auto home = S("Home", A::GoTo, 1.6f, 6.0f, "Home");
             home.next = {R(C::HourBetween, 1, 8.0f, "18"), R(C::HourBetween, 2, 18.0f, "22")};
             auto work = S("Work", A::GoTo, 1.6f, 6.0f, "Work");
             work.next = {R(C::HourBetween, 2, 18.0f, "22"), R(C::HourBetween, 0, 22.0f, "8")};
             auto stroll = S("Stroll", A::Wander, 1.2f, 8.0f);
             stroll.next = {R(C::HourBetween, 0, 22.0f, "8"), R(C::HourBetween, 1, 8.0f, "18")};
             b.states = {home, work, stroll};
             return b; }},
        {"Sim with needs", "Uses whatever Interaction best fills its lowest Stats (fridge, bed, shower, people...).", [] {
             BrainComponent b;
             b.states = {S("Live", A::Needs, 1.7f, 3.0f)};
             return b; }},
    };
    return p;
}
[[maybe_unused]] const char* kBrainTexts[] = {"Guard", "Patrol route", "Shy animal", "Predator", "Archer", "Companion", "Coward",
    "Villager with a day", "Sim with needs", "Watch", "Fight", "Flee", "Back to post", "Back to its spot", "Patrol", "Graze", "Run away", "Roam", "Hunt",
    "Shoot", "Follow", "Walk", "Home", "Work", "Stroll", "Live", "Idle", "Wander", "Go to", "Chase", "Keep away", "Needs", "Use something",
    "Always", "Sees a foe", "No foe for (s)", "Health below (%)", "Health above (%)", "Stat below", "Stat above", "In this state for (s)",
    "Hour is after", "Hour is before", "Flag is set", "Player closer than (m)", "Player further than (m)", "Further from home than (m)",
    "Arrived / done", "Gets hit", "Chance per second (%)", "Hour is between",
    "Walks around its spot; fights foes it sees; runs away when badly hurt; goes back to its post.",
    "Walks from Waypoint 1 to Waypoint 2... (objects named Waypoint), fights foes, then goes on.",
    "Grazes around; runs away when the player comes close or hurts it.",
    "Roams; hunts foes it sees; gives up after a while; runs when badly hurt.",
    "Keeps its distance from foes and shoots (give it a Bow or a gun in Abilities).",
    "Follows the player and fights the foes it sees.", "Walks around; runs from any foe.",
    "Home at night, at Work from 8 to 18, a stroll in the evening (objects named Home and Work).",
    "Uses whatever Interaction best fills its lowest Stats (fridge, bed, shower, people...)."};

const char* kActionHelp[] = {"Stands still", "Walks to random spots around its home (radius)", "Walks from one object to the next whose names start with the target",
                             "Walks to an object (target; empty = its home) and stays there", "Stays close to the target (empty = the player)",
                             "Runs to the nearest foe it sees", "Chases the nearest foe and uses its abilities (or hits up close)",
                             "Keeps the radius between itself and the nearest foe, and shoots", "Runs away from the nearest foe (or the player)",
                             "Walks to whatever Interaction best fills its lowest stats", "Walks to the target object and does the action named below"};

}   // namespace

// ------------------------------------------------------- old behaviours -> brains (3.6) ---
bool CanBecomeBrain(const std::string& t) { return t == "Enemy" || t == "Wanderer" || t == "Pedestrian"; }

bool BrainFromBehaviour(Entity e, const BehaviourSlot& sl) {
    auto num = [&](const char* k, float def) { auto it = sl.params.num.find(k); return it == sl.params.num.end() ? def : it->second; };
    auto text = [&](const char* k, const char* def) { auto it = sl.params.text.find(k); return it == sl.params.text.end() ? std::string(def) : it->second; };
    BrainComponent b;
    if (sl.type == "Enemy") {
        b.sight = num("sightRange", 15.0f);
        auto patrol = S("Patrol", A::Wander, num("walkSpeed", 1.5f), num("patrolRadius", 6.0f));
        patrol.next = {R(C::SeesFoe, 1), R(C::GetsHit, 1)};
        auto fight = S("Fight", A::Fight, num("chaseSpeed", 4.0f), num("attackRange", 1.6f));
        fight.damage = num("damage", 15.0f);
        fight.next = {R(C::NoFoe, 2, 4.0f)};
        auto back = S("Back to its spot", A::GoTo, num("walkSpeed", 1.5f));
        back.next = {R(C::SeesFoe, 1), R(C::Arrived, 0)};
        b.states = {patrol, fight, back};
    } else if (sl.type == "Wanderer") {
        auto walk = S("Wander", A::Wander, num("speed", 1.4f), num("radius", 12.0f));
        b.states = {walk};
    } else if (sl.type == "Pedestrian") {
        auto walk = S("Walk", A::Wander, num("walkSpeed", 1.3f), num("radius", 20.0f));
        walk.next = {R(C::GetsHit, 1)};
        auto run = S("Run away", A::Flee, num("runSpeed", 4.5f));
        run.next = {R(C::InStateFor, 0, 6.0f)};
        b.states = {walk, run};
    } else return false;
    (void)text;
    e.Add<BrainComponent>(b);
    return true;
}


void Editor::DetailsAI(Entity e) {
    auto* b = e.TryGet<BrainComponent>();
    if (!b) return;
    bool open = ImGui::CollapsingHeader((std::string(ICON_ROBOT "  ") + T("Brain (AI)") + "###brain").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("States: in each one it does one thing, and its rules say when to go to another state. The first state is where it starts."));
    if (!open) return;
    ImGui::PushItemWidth(-150.0f);
    ImGui::SliderFloat(T("Sees foes up to"), &b->sight, 1.0f, 100.0f, "%.0f m");
    ImGui::PopItemWidth();
    ImGui::Checkbox(T("Finds its way around walls"), &b->paths);
    ImGui::SameLine();
    ImGui::Checkbox(T("Show its state (testing)"), &b->showState);
    std::vector<std::string> names;
    for (auto& st : b->states) names.push_back(st.name);
    int remove = -1, moveUp = -1;
    for (size_t i = 0; i < b->states.size(); ++i) {
        auto& st = b->states[i];
        ImGui::PushID((int)i);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, i == 0 ? ImVec4(0.14f, 0.17f, 0.15f, 1.0f) : ImVec4(0.13f, 0.15f, 0.18f, 1.0f));
        ImGui::BeginChild("##st", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        int action = std::clamp(st.action, 0, (int)BrainAction::Count - 1);
        std::string head = st.name + "   (" + T(BrainActionName((BrainAction)action)) + ")" + (i == 0 ? std::string("   ") + T("start") : "");
        bool node = ImGui::TreeNodeEx("##n", ImGuiTreeNodeFlags_DefaultOpen * (b->states.size() <= 3), "%s", head.c_str());
        float right = ImGui::GetContentRegionAvail().x;
        if (i > 0) {
            ImGui::SameLine(right - 30);
            if (ImGui::SmallButton(ICON_ARROW_UP)) moveUp = (int)i;
        }
        ImGui::SameLine(right - 4);
        if (ImGui::SmallButton(ICON_TRASH)) remove = (int)i;
        if (node) {
            ImGui::PushItemWidth(-150.0f);
            TextField(T("Name"), st.name);
            if (ImGui::BeginCombo(T("Does"), T(BrainActionName((BrainAction)action)))) {
                for (int k = 0; k < (int)BrainAction::Count; ++k) {
                    if (ImGui::Selectable(T(BrainActionName((BrainAction)k)), k == action)) st.action = k;
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(kActionHelp[k]));
                }
                ImGui::EndCombo();
            }
            BrainAction a = (BrainAction)action;
            if (a == BrainAction::GoTo || a == BrainAction::Follow || a == BrainAction::Patrol || a == BrainAction::Interact)
                TextField(a == BrainAction::Patrol ? T("Names start with") : T("Object"), st.target,
                          a == BrainAction::Patrol ? "Waypoint" : a == BrainAction::Follow ? T("empty = the player") : a == BrainAction::GoTo ? T("empty = its home") : "Fridge");
            if (a == BrainAction::Interact) TextField(T("Action"), st.arg, T("empty = its first"));
            if (a != BrainAction::Idle) ImGui::SliderFloat(T("Speed"), &st.speed, 0.3f, 12.0f, "%.1f m/s");
            if (a == BrainAction::Wander || a == BrainAction::KeepAway || a == BrainAction::Follow)
                ImGui::SliderFloat(a == BrainAction::Wander ? T("Area") : T("Distance"), &st.radius, 0.5f, 40.0f, "%.1f m");
            if (a == BrainAction::Fight && !e.Has<AbilitiesComponent>()) {
                ImGui::DragFloat(T("Hit (no abilities)"), &st.damage, 0.5f, 0.0f, 1000.0f, "%.0f");
            }
            TextField(T("Animation"), st.anim, T("empty = by itself"));
            ImGui::PopItemWidth();
            Note(T("When... go to:"));
            int removeRule = -1;
            for (size_t r = 0; r < st.next.size(); ++r) {
                auto& rule = st.next[r];
                ImGui::PushID((int)r);
                int when = std::clamp(rule.when, 0, (int)BrainCondition::Count - 1);
                ImGui::SetNextItemWidth(170.0f);
                if (ImGui::BeginCombo("##w", T(BrainConditionName((BrainCondition)when)), ImGuiComboFlags_HeightLarge)) {
                    for (int k = 0; k < (int)BrainCondition::Count; ++k)
                        if (ImGui::Selectable(T(BrainConditionName((BrainCondition)k)), k == when)) rule.when = k;
                    ImGui::EndCombo();
                }
                BrainCondition c = (BrainCondition)when;
                if (c == BrainCondition::StatBelow || c == BrainCondition::StatAbove || c == BrainCondition::FlagSet || c == BrainCondition::HasStatus) {
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(80.0f);
                    TextField("##a", rule.arg, c == BrainCondition::FlagSet ? "flag" : c == BrainCondition::HasStatus ? "Poison" : "Hunger");
                }
                if (c != BrainCondition::Always && c != BrainCondition::SeesFoe && c != BrainCondition::FlagSet && c != BrainCondition::Arrived &&
                    c != BrainCondition::GetsHit && c != BrainCondition::HasStatus) {
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(55.0f);
                    ImGui::DragFloat("##v", &rule.value, 0.1f, 0.0f, 1000.0f, "%.0f");
                }
                if (c == BrainCondition::HourBetween) {
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(40.0f);
                    TextField("##to", rule.arg, "18");
                }
                ImGui::SameLine();
                ImGui::TextUnformatted(ICON_ARROW_RIGHT);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(std::max(70.0f, ImGui::GetContentRegionAvail().x - 28.0f));
                int to = std::clamp(rule.to, 0, std::max(0, (int)names.size() - 1));
                if (ImGui::BeginCombo("##to2", names.empty() ? "" : names[to].c_str())) {
                    for (int k = 0; k < (int)names.size(); ++k) if (ImGui::Selectable(names[k].c_str(), k == to)) rule.to = k;
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton(ICON_XMARK)) removeRule = (int)r;
                ImGui::PopID();
            }
            if (removeRule >= 0) st.next.erase(st.next.begin() + removeRule);
            if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("Add a rule")).c_str())) st.next.push_back({(int)BrainCondition::SeesFoe, "", 0.0f, 0});
            Note(T("When it enters this state (Whatever touched it = the foe):"));
            StepsEditor("##enter", st.onEnter);
            ImGui::TreePop();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    auto fixRules = [&](int removed, int a2, int b2) {   // keep "go to" pointing at the same states
        for (auto& st : b->states)
            for (auto& r : st.next) {
                if (removed >= 0) { if (r.to == removed) r.to = 0; else if (r.to > removed) --r.to; }
                else if (r.to == a2) r.to = b2;
                else if (r.to == b2) r.to = a2;
            }
    };
    if (remove >= 0) { b->states.erase(b->states.begin() + remove); fixRules(remove, -1, -1); b->current = -1; Snapshot(); }
    if (moveUp > 0) { std::swap(b->states[moveUp], b->states[moveUp - 1]); fixRules(-1, moveUp, moveUp - 1); b->current = -1; Snapshot(); }
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add state")).c_str())) {
        BrainState st;
        st.name = "State " + std::to_string(b->states.size() + 1);
        b->states.push_back(st);
        Snapshot();
    }
    ImGui::SameLine();
    if (ImGui::Button((std::string(ICON_LAYER_GROUP "  ") + T("From a preset...")).c_str())) ImGui::OpenPopup("##bpreset");
    if (ImGui::BeginPopup("##bpreset")) {
        for (auto& p : BrainPresets()) {
            if (ImGui::MenuItem(T(p.name))) {
                BrainComponent made = p.make();
                b->states = made.states;
                b->sight = made.sight;
                b->current = -1;
                Snapshot();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(p.tip));
        }
        ImGui::EndPopup();
    }
    if (ImGui::SmallButton((std::string(ICON_TRASH "  ") + T("Remove brain")).c_str())) { e.Remove<BrainComponent>(); Snapshot(); }
}

}   // namespace editor
