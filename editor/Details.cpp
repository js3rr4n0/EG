// Details panel: everything about the selected object, edited visually - shape sliders, behaviour
// cards with their settings, "When ... -> Do ..." rules, looks, physics, health and the rest.
#include "Editor.h"
#include "Icons.h"
#include "Lang.h"
#include "../game/Lua.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace editor {

// ------------------------------------------------------------------ helpers ---
const char* BehaviourIcon(const std::string& name) {
    static const std::pair<const char*, const char*> map[] = {
        {"eye", "eye"}, {"arrows", "arrows-up-down-left-right"}, {"jump", "person-running"}, {"car", "car"}, {"horse", "horse"},
        {"coin", "coins"}, {"heart", "heart"}, {"key", "key"}, {"door", "door-open"}, {"flag", "flag"}, {"trophy", "trophy"},
        {"skull", "skull"}, {"up", "arrow-up"}, {"portal", "atom"}, {"rotate", "rotate-right"}, {"move", "arrows-rotate"},
        {"fire", "fire"}, {"spawn", "layer-group"}, {"paw", "paw"}, {"enemy", "skull"}, {"turret", "tower-observation"},
        {"talk", "comments"}, {"walk", "person-walking"}, {"bullet", "burst"}, {"gun", "gun"}, {"bomb", "bomb"}, {"route", "route"},
        {"person", "person"}, {"building", "building"}, {"stairs", "arrow-up"}, {"ramp", "mound"}, {"wall", "border-all"},
        {"road", "road"}, {"crossroads", "signs-post"}, {"fence", "grip-lines-vertical"}, {"lamp", "lightbulb"}, {"box", "box"},
        {"barrel", "bomb"}, {"bench", "chair"}, {"shop", "store"}, {"tent", "tent"}};
    for (auto& [k, v] : map) if (name == k) return IconByName(v);
    return IconByName(name.empty() ? "puzzle-piece" : name.c_str());
}

static void SectionTitle(const char* icon, const char* title, const char* tip = nullptr) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
    ImGui::Text("%s  %s", icon, title);
    ImGui::PopStyleColor();
    if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
    ImGui::Separator();
}

template <typename C, typename Fn>
static void ComponentSection(Entity e, const char* icon, const char* name, Fn&& body, bool removable = true) {
    C* c = e.TryGet<C>();
    if (!c) return;
    ImGui::PushID(name);
    ImGui::Spacing();
    std::string title = std::string(icon) + "  " + name;
    bool open = ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    bool remove = false;
    if (removable) {
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 16.0f);
        if (ImGui::SmallButton(ICON_XMARK)) remove = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Remove"));
    }
    if (open) {
        ImGui::Indent(4.0f);
        body(*c);
        ImGui::Unindent(4.0f);
    }
    ImGui::PopID();
    if (remove) e.Remove<C>();
}

bool ComboT(const char* label, int* value, std::initializer_list<const char*> items) {
    int n = (int)items.size(), cur = *value < 0 || *value >= n ? 0 : *value;
    bool changed = false;
    if (ImGui::BeginCombo(label, T(*(items.begin() + cur)))) {
        int i = 0;
        for (const char* it : items) {
            if (ImGui::Selectable(T(it), i == *value)) { *value = i; changed = true; }
            ++i;
        }
        ImGui::EndCombo();
    }
    return changed;
}

static std::vector<std::string> SplitChoices(const std::string& s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find('|', a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

bool TextField(const char* label, std::string& value, const char* hint, bool multiline) {
    char buf[1024];
    std::snprintf(buf, sizeof(buf), "%s", value.c_str());
    bool changed = multiline ? ImGui::InputTextMultiline(label, buf, sizeof(buf), {-1, 54})
                             : hint ? ImGui::InputTextWithHint(label, hint, buf, sizeof(buf)) : ImGui::InputText(label, buf, sizeof(buf));
    if (changed) value = buf;
    return changed;
}

const std::vector<std::string>& Editor::EntityNames() {
    if ((m_namesTimer -= ImGui::GetIO().DeltaTime) <= 0.0f) {
        m_entityNames.clear();
        m_scene->Each([&](Entity e) {
            const std::string& n = e.Name();
            if (n.rfind("__", 0) == 0 || e.Get<TagComponent>().tag == "__internal") return;
            if (std::find(m_entityNames.begin(), m_entityNames.end(), n) == m_entityNames.end()) m_entityNames.push_back(n);
        });
        std::sort(m_entityNames.begin(), m_entityNames.end());
        m_namesTimer = 1.0f;
    }
    return m_entityNames;
}

// One parameter of a behaviour or a shape, with the right widget for its type.
bool Editor::ParamEditor(const ParamInfo& p, BehaviourParams& params) {
    bool changed = false;
    std::string label = std::string(T(p.label)) + "##" + p.key;
    auto num = [&](float def) -> float& { auto it = params.num.find(p.key); if (it == params.num.end()) it = params.num.emplace(p.key, def).first; return it->second; };
    auto text = [&]() -> std::string& { auto it = params.text.find(p.key); if (it == params.text.end()) it = params.text.emplace(p.key, p.defText).first; return it->second; };
    static std::vector<std::string> sounds, models;
    static float refresh = 0.0f;
    if ((refresh -= ImGui::GetIO().DeltaTime) <= 0.0f) {
        sounds = ListAssets("sounds", {".wav", ".mp3", ".ogg", ".flac"});
        models = ListAssets("models", {".glb", ".gltf", ".fbx", ".obj"});
        for (const char* m : {"Sword", "Shield", "Bow", "Staff", "Glider"}) models.push_back(m);
        refresh = 3.0f;
    }
    switch (p.type) {
        case ParamType::Float: {
            float& v = num(p.def);
            changed = ImGui::SliderFloat(label.c_str(), &v, p.min, p.max, "%.2f", ImGuiSliderFlags_None);
            break;
        }
        case ParamType::Int: {
            float& v = num(p.def);
            int iv = (int)std::lround(v);
            if (ImGui::SliderInt(label.c_str(), &iv, (int)p.min, (int)p.max)) { v = (float)iv; changed = true; }
            break;
        }
        case ParamType::Bool: {
            float& v = num(p.def);
            bool b = v > 0.5f;
            if (ImGui::Checkbox(label.c_str(), &b)) { v = b ? 1.0f : 0.0f; changed = true; }
            break;
        }
        case ParamType::Choice: {
            float& v = num(p.def);
            auto opts = SplitChoices(p.choices);
            int cur = glm::clamp((int)std::lround(v), 0, (int)opts.size() - 1);
            if (ImGui::BeginCombo(label.c_str(), T(opts[cur]))) {
                for (int i = 0; i < (int)opts.size(); ++i)
                    if (ImGui::Selectable(T(opts[i]), i == cur)) { v = (float)i; changed = true; }
                ImGui::EndCombo();
            }
            break;
        }
        case ParamType::ClassRef: {
            float& v = num(p.def);
            const auto& cls = m_scene->Classes();
            int cur = glm::clamp((int)std::lround(v), 0, (int)cls.size() - 1);
            if (ImGui::BeginCombo(label.c_str(), cls.empty() ? "-" : cls[cur].name.c_str())) {
                for (int i = 0; i < (int)cls.size(); ++i)
                    if (ImGui::Selectable(cls[i].name.c_str(), i == cur)) { v = (float)i; changed = true; }
                ImGui::EndCombo();
            }
            break;
        }
        case ParamType::Vec3: {
            glm::vec3 v = p.defVec;
            for (int i = 0; i < 3; ++i) { auto it = params.num.find(p.key + "." + "xyz"[i]); if (it != params.num.end()) v[i] = it->second; }
            if (ImGui::DragFloat3(label.c_str(), glm::value_ptr(v), 0.05f)) {
                for (int i = 0; i < 3; ++i) params.num[p.key + "." + "xyz"[i]] = v[i];
                changed = true;
            }
            break;
        }
        case ParamType::Color: {
            glm::vec4 v = p.defVec;
            for (int i = 0; i < 4; ++i) { auto it = params.num.find(p.key + "." + "rgba"[i]); if (it != params.num.end()) v[i] = it->second; }
            if (ImGui::ColorEdit4(label.c_str(), glm::value_ptr(v), ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaPreviewHalf)) {
                for (int i = 0; i < 4; ++i) params.num[p.key + "." + "rgba"[i]] = v[i];
                changed = true;
            }
            break;
        }
        case ParamType::Entity: {
            std::string& v = text();
            if (ImGui::BeginCombo(label.c_str(), v.empty() ? T("(choose an object)") : v.c_str(), ImGuiComboFlags_HeightLarge)) {
                for (auto& n : EntityNames()) if (ImGui::Selectable(n.c_str(), n == v)) { v = n; changed = true; }
                ImGui::EndCombo();
            }
            break;
        }
        case ParamType::Sound: {
            std::string& v = text();
            if (ImGui::BeginCombo(label.c_str(), v.empty() ? T("(none)") : fs::path(v).filename().string().c_str())) {
                if (ImGui::Selectable(T("(none)"), v.empty())) { v.clear(); changed = true; }
                for (auto& s : sounds) if (ImGui::Selectable(s.c_str(), s == v)) { v = s; changed = true; Audio::Play(s, 0.6f); }
                ImGui::EndCombo();
            }
            break;
        }
        case ParamType::Model: {
            std::string& v = text();
            changed = AssetCombo(label.c_str(), v, models);
            break;
        }
        case ParamType::Script: {   // 4.0: a Lua file, a new one from a template, its error
            static std::vector<std::string> scripts;
            static float scrRefresh = 0.0f;
            if ((scrRefresh -= ImGui::GetIO().DeltaTime) <= 0.0f) { scripts = ListAssets("scripts", {".lua"}); scrRefresh = 2.0f; }
            std::string& v = text();
            changed = AssetCombo(label.c_str(), v, scripts);
            if (ImGui::SmallButton((std::string(ICON_PLUS "  ") + T("New script")).c_str())) {
                std::string base;
                Entity sel = Selected();
                for (char c : sel.Valid() ? sel.Get<TagComponent>().name : std::string("script"))
                    base += std::isalnum((unsigned char)c) ? (char)std::tolower((unsigned char)c) : '_';
                if (base.empty()) base = "script";
                fs::path dir = fs::path(ProjectRoot().empty() ? AssetRoot() : ProjectRoot()) / "scripts";
                std::error_code ec;
                fs::create_directories(dir, ec);
                std::string name = base + ".lua";
                for (int k = 2; fs::exists(dir / name); ++k) name = base + "_" + std::to_string(k) + ".lua";
                char buf[2048];
                std::snprintf(buf, sizeof(buf), game::kLuaTemplate, name.c_str());
                std::ofstream(dir / name) << buf;
                v = "scripts/" + name;
                scrRefresh = 0.0f;
                changed = true;
                EMBER_INFO("New script: %s", (dir / name).string().c_str());
            }
            if (!v.empty()) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", AssetPath(v).c_str());
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Open it in any text editor (Notepad, VS Code...). The game runs the new version when you save it, even while playing."));
                const std::string& err = game::LuaError(v);
                if (!err.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.45f, 0.35f, 1.0f));
                    ImGui::TextWrapped("%s", err.c_str());
                    ImGui::PopStyleColor();
                }
            }
            break;
        }
        case ParamType::Texture: {
            static std::vector<std::string> textures;
            static float texRefresh = 0.0f;
            if ((texRefresh -= ImGui::GetIO().DeltaTime) <= 0.0f) { textures = ListAssets("textures", {".png", ".jpg", ".jpeg", ".tga"}); texRefresh = 3.0f; }
            std::string& v = text();
            changed = AssetCombo(label.c_str(), v, textures);
            break;
        }
        default: {
            std::string& v = text();
            if (p.key == "conversation") {   // pick from the Story window (several: a|b|c typed by hand)
                changed = TextField(label.c_str(), v, T("from the Story window"));
                if (!m_scene->dialogues.empty()) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(ICON_COMMENTS "##pickconv")) ImGui::OpenPopup("##convs");
                    if (ImGui::BeginPopup("##convs")) {
                        for (auto& d : m_scene->dialogues)
                            if (ImGui::Selectable(d.id.c_str())) { v = v.empty() ? d.id : v + "|" + d.id; changed = true; }
                        if (!v.empty() && ImGui::Selectable(T("(clear)"))) { v.clear(); changed = true; }
                        ImGui::EndPopup();
                    }
                }
                break;
            }
            bool longText = p.key == "lines" || v.size() > 40;
            if (longText) {
                ImGui::TextUnformatted(T(p.label));
                changed = TextField(("##" + p.key).c_str(), v, nullptr, true);
            } else changed = TextField(label.c_str(), v);
            break;
        }
    }
    if (!p.tip.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T(p.tip));
    return changed;
}

// ---------------------------------------------------------------- behaviours ---
void Editor::DetailsBehaviours(Entity e) {
    SectionTitle(ICON_PUZZLE_PIECE, T("Behaviours"), T("What this object does. Add as many as you like - no code needed."));
    auto* sc = e.TryGet<ScriptComponent>();
    int remove = -1;
    if (sc) {
        for (size_t i = 0; i < sc->slots.size(); ++i) {
            auto& sl = sc->slots[i];
            const BehaviourInfo* info = ScriptRegistry::Info(sl.type);
            ImGui::PushID((int)i);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.15f, 0.15f, 0.17f, 1.0f));
            ImGui::BeginChild("##card", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
            ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
            ImGui::TextUnformatted(BehaviourIcon(info ? info->icon : ""));
            ImGui::PopStyleColor();
            ImGui::SameLine();
            ImGui::TextUnformatted(info && !info->name.empty() ? T(info->name) : sl.type.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 48.0f);
            ImGui::Checkbox("##on", &sl.enabled);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("On / off"));
            ImGui::SameLine();
            ImGui::BeginDisabled(m_state == State::Play);
            if (ImGui::SmallButton(ICON_XMARK)) remove = (int)i;
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Remove behaviour"));
            if (info && !info->description.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.65f, 0.65f, 0.7f, 1.0f));
                ImGui::TextWrapped("%s", T(info->description));
                ImGui::PopStyleColor();
            }
            if (info) {
                ImGui::PushItemWidth(-150.0f);
                for (auto& p : info->params) ParamEditor(p, sl.params);
                ImGui::PopItemWidth();
            } else ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "%s", T("Unknown behaviour (missing in this version)."));
            if (CanBecomeBrain(sl.type) && !e.Has<BrainComponent>() && m_state != State::Play) {
                if (ImGui::SmallButton((std::string(ICON_ROBOT "  ") + T("Turn into a Brain")).c_str()) && BrainFromBehaviour(e, sl)) remove = (int)i;
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", T("Replaces this behaviour with a Brain that does the same. Then you can change it state by state: add fleeing, a daily routine, talking..."));
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopID();
        }
        if (remove >= 0) {
            sc->slots.erase(sc->slots.begin() + remove);
            if (sc->slots.empty()) e.Remove<ScriptComponent>();
            Snapshot();
        }
    }
    ImGui::BeginDisabled(m_state == State::Play);
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add behaviour")).c_str(), {-1, 28})) ImGui::OpenPopup("##addbeh");
    ImGui::EndDisabled();
    if (m_state == State::Play && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T("Stop the game to add or remove behaviours."));
    BehaviourPicker(e);
}

void Editor::BehaviourPicker(Entity e) {
    ImGui::SetNextWindowSize({560, 520}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopup("##addbeh")) return;
    static char search[64] = "";
    ImGui::SetNextItemWidth(-1);
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputTextWithHint("##s", T("Search behaviours..."), search, sizeof(search));
    std::string s = search;
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    static const char* order[] = {"Players", "Characters", "Vehicles", "Items", "Level", "Combat", "Movement", "Effects", "Cameras"};
    ImGui::BeginChild("##list");
    for (const char* cat : order) {
        bool header = false;
        for (auto& [type, entry] : ScriptRegistry::All()) {
            const BehaviourInfo& info = entry.info;
            if (info.hidden || info.category != cat) continue;
            std::string hay = info.name + " " + T(info.name) + " " + info.description;
            std::transform(hay.begin(), hay.end(), hay.begin(), ::tolower);
            if (!s.empty() && hay.find(s) == std::string::npos) continue;
            if (!header) { ImGui::SeparatorText(T(cat)); header = true; }
            ImGui::PushID(type.c_str());
            bool has = e.Has<ScriptComponent>() && e.Get<ScriptComponent>().Has(type);
            ImGui::BeginDisabled(has);
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            float h = 50.0f;
            if (ImGui::Selectable("##pick", false, 0, {w, h})) {
                auto& sl = e.GetOrAdd<ScriptComponent>().Add(type);
                ScriptRegistry::ApplyDefaults(sl);
                if (info.setup) info.setup(e);
                Snapshot();
                ImGui::CloseCurrentPopup();
            }
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImGui::PushFont(nullptr, 22.0f);
            dl->AddText({p0.x + 8, p0.y + 12}, ImGui::GetColorU32(kAccent), BehaviourIcon(info.icon));
            ImGui::PopFont();
            dl->AddText({p0.x + 46, p0.y + 4}, IM_COL32(235, 235, 240, 255), T(info.name));
            dl->AddText(nullptr, ImGui::GetFontSize() * 0.92f, {p0.x + 46, p0.y + 22}, IM_COL32(160, 160, 170, 255), T(info.description), nullptr, w - 56);
            ImGui::EndDisabled();
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::EndPopup();
}

// --------------------------------------------------------------------- rules ---
static const char* kTriggerNames[] = {"When the game starts", "When the player touches it", "When the player presses E nearby",
                                      "When a key is pressed", "Every few seconds", "After some seconds", "When it dies",
                                      "When it is destroyed", "When the score reaches", "When everything is collected",
                                      "When anything touches it", "When the player leaves it", "When a stat runs out",
                                      "When a stat drops below", "When a new day starts", "When the clock reaches",
                                      "When an action is done here", "When an item is used", "When it reaches a level",
                                      "When it gets hit", "When it grows", "When it changes form"};
static const char* kActionNames[] = {"Show a message", "Set the objective", "Play a sound", "Spawn an effect", "Destroy", "Break",
                                     "Turn on", "Turn off", "Move", "Rotate", "Teleport the player", "Add score", "Hurt the player",
                                     "Heal the player", "Give an item", "Win the game", "Lose the game", "Play a cinematic",
                                     "Load another level", "Push", "Spawn a copy", "Save checkpoint", "Shake the camera",
                                     "Set on fire", "Put out fire", "Change the weather", "Change the time of day", "Take an item",
                                     "Start a quest", "Quest: next step", "Complete a quest", "Start a conversation", "Set a story flag",
                                     "Change a stat", "Set a stat", "Sleep until (next day)", "Skip time", "Open a shop", "Open the bag",
                                     "Hurt (damage type)", "Give experience", "Use an ability", "Change team",
                                     "Change the brain's state", "Harvest", "Water", "Change form", "Save the game", "Load the saved game",
                                     "Give a status effect", "Cure a status effect", "Open crafting", "Wear an item",
                                     "Play music"};
static const char* kWeatherNames[] = {"Clear", "Cloudy", "Rain", "Storm", "Fog", "Snow"};

bool Editor::TargetEditor(const char* id, std::string& target) {
    ImGui::PushID(id);
    int kind = target.empty() ? 0 : target == "@player" ? 1 : target == "@other" ? 2 : target.rfind("tag:", 0) == 0 ? 4 : 3;
    const char* kinds[] = {"This object", "The player", "Whatever touched it", "Object named...", "Everything tagged..."};
    bool changed = false;
    ImGui::SetNextItemWidth(170);
    if (ImGui::BeginCombo("##kind", T(kinds[kind]))) {
        for (int i = 0; i < 5; ++i)
            if (ImGui::Selectable(T(kinds[i]), i == kind)) {
                kind = i;
                target = i == 0 ? "" : i == 1 ? "@player" : i == 2 ? "@other" : i == 3 ? "name:" : "tag:";
                changed = true;
            }
        ImGui::EndCombo();
    }
    if (kind == 3) {
        std::string name = target.size() > 5 ? target.substr(5) : "";
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##name", name.empty() ? T("(choose)") : name.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (auto& n : EntityNames()) if (ImGui::Selectable(n.c_str(), n == name)) { target = "name:" + n; changed = true; }
            ImGui::EndCombo();
        }
    } else if (kind == 4) {
        std::string tag = target.substr(4);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        if (TextField("##tag", tag, "Enemy, Collectible...")) { target = "tag:" + tag; changed = true; }
    }
    ImGui::PopID();
    return changed;
}

bool Editor::StepsEditor(const char* id, std::vector<RuleStep>& steps) {
    ImGui::PushID(id);
    size_t before = steps.size();
    int removeStep = -1;
    for (size_t si = 0; si < steps.size(); ++si) {
        RuleStep& st = steps[si];
        ImGui::PushID((int)si);
        ImGui::Indent(10.0f);
        int act = (int)st.action;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 34);
        if (ImGui::BeginCombo("##do", T(kActionNames[glm::clamp(act, 0, (int)RuleAction::Count - 1)]), ImGuiComboFlags_HeightLarge)) {
            for (int i = 0; i < (int)RuleAction::Count; ++i) if (ImGui::Selectable(T(kActionNames[i]), i == act)) st.action = (RuleAction)i;
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_XMARK)) removeStep = (int)si;
        ImGui::PushItemWidth(-150.0f);
        switch (st.action) {
            case RuleAction::ShowMessage:
                TextField(T("Message"), st.text);
                ImGui::SliderFloat(T("Seconds"), &st.value, 0.5f, 15.0f, "%.1f s");
                break;
            case RuleAction::SetObjective: TextField(T("Objective"), st.text); break;
            case RuleAction::Win: case RuleAction::Lose: TextField(T("Message"), st.text); break;
            case RuleAction::PlaySound: case RuleAction::PlayMusic: {
                static std::vector<std::string> snd;
                if (snd.empty()) { snd = ListAssets("sounds", {".wav", ".mp3", ".ogg", ".flac"}); for (auto& m : ListAssets("music", {".wav", ".mp3", ".ogg", ".flac"})) snd.push_back(m); }
                AssetCombo(st.action == RuleAction::PlayMusic ? T("Music") : T("Sound"), st.text, snd);
                ImGui::SliderFloat(T("Volume"), &st.value, 0.0f, 1.0f);
                if (st.action == RuleAction::PlaySound) {
                    TargetEditor("t", st.target);
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("With a target the sound comes from there (louder up close)."));
                }
                break;
            }
            case RuleAction::SpawnEffect: {
                if (ImGui::BeginCombo(T("Effect"), st.text.empty() ? "Sparks" : st.text.c_str())) {
                    for (auto& p : ParticlePresets()) if (ImGui::Selectable(p.c_str(), p == st.text)) st.text = p;
                    ImGui::EndCombo();
                }
                TargetEditor("t", st.target);
                ImGui::SliderFloat(T("Size"), &st.value, 0.1f, 5.0f);
                break;
            }
            case RuleAction::Destroy: case RuleAction::Break: case RuleAction::Enable: case RuleAction::Disable:
            case RuleAction::Ignite: case RuleAction::Extinguish: case RuleAction::PlayCinematic:
                TargetEditor("t", st.target);
                break;
            case RuleAction::Move: case RuleAction::Rotate:
                TargetEditor("t", st.target);
                ImGui::DragFloat3(st.action == RuleAction::Move ? T("By (metres)") : T("By (degrees)"), glm::value_ptr(st.vec), 0.1f);
                ImGui::SliderFloat(T("Over (seconds)"), &st.value, 0.0f, 10.0f, "%.1f s");
                break;
            case RuleAction::TeleportPlayer: case RuleAction::SpawnCopy:
                TargetEditor("t", st.target);
                ImGui::DragFloat3(T("Offset"), glm::value_ptr(st.vec), 0.1f);
                break;
            case RuleAction::Push:
                TargetEditor("t", st.target);
                ImGui::DragFloat3(T("Force"), glm::value_ptr(st.vec), 0.1f);
                break;
            case RuleAction::AddScore: { int v = (int)st.value; if (ImGui::DragInt(T("Points"), &v, 0.2f, -100000, 100000)) st.value = (float)v; break; }
            case RuleAction::DamagePlayer: case RuleAction::HealPlayer: ImGui::DragFloat(T("Amount"), &st.value, 0.5f, 0.0f, 1000.0f); break;
            case RuleAction::GiveItem: case RuleAction::TakeItem: TextField(T("Item"), st.text, "Gold key"); break;
            case RuleAction::StartQuest: case RuleAction::QuestStep: case RuleAction::CompleteQuest:
                QuestPicker(T("Quest"), st.text, *m_scene);
                break;
            case RuleAction::StartConversation:
                ConversationPicker(T("Conversation"), st.text, *m_scene);
                TargetEditor("t", st.target);
                break;
            case RuleAction::SetFlag: {
                TextField(T("Flag"), st.text, "door_open");
                int v = (int)st.value;
                if (ImGui::InputInt(T("Value"), &v)) st.value = (float)v;
                break;
            }
            case RuleAction::LoadScene: {
                static std::vector<std::string> scenes;
                scenes = ListAssets("scenes", {".scene.json"});
                AssetCombo(T("Level"), st.text, scenes);
                break;
            }
            case RuleAction::ShakeCamera: ImGui::SliderFloat(T("Strength"), &st.value, 0.05f, 2.0f); break;
            case RuleAction::SetWeather: {
                int w = glm::clamp((int)std::lround(st.value), 0, 5);
                if (ImGui::BeginCombo(T("Weather"), T(kWeatherNames[w]))) {
                    for (int i = 0; i < 6; ++i) if (ImGui::Selectable(T(kWeatherNames[i]), i == w)) st.value = (float)i;
                    ImGui::EndCombo();
                }
                break;
            }
            case RuleAction::SetTime: ImGui::SliderFloat(T("Hour"), &st.value, 0.0f, 24.0f, "%.1f h"); break;
            case RuleAction::ChangeStat: case RuleAction::SetStat:
                TargetEditor("t", st.target);
                TextField(T("Stat"), st.text, "Hunger, Energy, Health, Money...");
                ImGui::DragFloat(st.action == RuleAction::ChangeStat ? T("Amount (+ / -)") : T("Value"), &st.value, 0.5f, -100000.0f, 100000.0f);
                break;
            case RuleAction::SleepUntil: ImGui::SliderFloat(T("Wake up at"), &st.value, 0.0f, 24.0f, "%.1f h"); break;
            case RuleAction::SkipTime: ImGui::DragFloat(T("Hours"), &st.value, 0.1f, 0.0f, 240.0f, "%.1f h"); break;
            case RuleAction::OpenShop:
                TargetEditor("t", st.target);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("An object with a Shop (This object = this one)."));
                break;
            case RuleAction::Hurt:
                TargetEditor("t", st.target);
                ImGui::DragFloat(T("Damage"), &st.value, 0.5f, -100000.0f, 100000.0f, "%.0f");
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Negative heals"));
                if (ImGui::BeginCombo(T("Damage type"), st.text.empty() ? T("(none)") : T(st.text.c_str()))) {
                    if (ImGui::Selectable(T("(none)"), st.text.empty())) st.text.clear();
                    for (auto& t : m_scene->combat.damageTypes) if (ImGui::Selectable(T(t.c_str()), t == st.text)) st.text = t;
                    ImGui::EndCombo();
                }
                break;
            case RuleAction::GiveXP:
                TargetEditor("t", st.target);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("This object = the player when empty"));
                ImGui::DragFloat(T("Experience"), &st.value, 1.0f, -100000.0f, 100000.0f, "%.0f");
                break;
            case RuleAction::UseAbility:
                TargetEditor("t", st.target);
                TextField(T("Ability"), st.text, "Fireball, Ground slam...");
                break;
            case RuleAction::SetTeam:
                TargetEditor("t", st.target);
                TextField(T("Team"), st.text, T("empty = no team"));
                break;
            case RuleAction::SetBrainState:
                TargetEditor("t", st.target);
                TextField(T("State"), st.text, "Fight, Flee, Home...");
                break;
            case RuleAction::Harvest:
            case RuleAction::Water:
                TargetEditor("t", st.target);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Something with Growth (This object = this one). The harvest goes to Whatever touched it, or the player."));
                break;
            case RuleAction::ChangeForm:
                TargetEditor("t", st.target);
                TextField(T("Form"), st.text, T("empty = back to normal"));
                break;
            case RuleAction::SaveGame:
            case RuleAction::LoadGame:
                TextField(T("Slot"), st.text, "slot1");
                break;
            case RuleAction::GiveStatus:
            case RuleAction::CureStatus: {
                TargetEditor("t", st.target);
                std::vector<std::string> names;
                for (auto& d : m_scene->statusDefs) names.push_back(d.name);
                for (auto& d : StatusPresets()) if (std::find(names.begin(), names.end(), d.name) == names.end()) names.push_back(d.name);
                const char* none = st.action == RuleAction::CureStatus ? T("All of them") : "";
                if (ImGui::BeginCombo(T("Status effect"), st.text.empty() ? none : GT(st.text.c_str()))) {
                    if (st.action == RuleAction::CureStatus && ImGui::Selectable(T("All of them"), st.text.empty())) st.text.clear();
                    for (auto& n : names) if (ImGui::Selectable(n.c_str(), n == st.text)) st.text = n;
                    ImGui::EndCombo();
                }
                if (st.action == RuleAction::GiveStatus)
                    ImGui::SliderFloat(T("Seconds"), &st.value, 0.0f, 60.0f, st.value <= 0.0f ? T("its own") : "%.1f s");
                break;
            }
            case RuleAction::OpenCrafting:
                TextField(T("Station"), st.text, T("empty = things made anywhere; Workbench, Alchemy table..."));
                break;
            case RuleAction::Equip:
                TargetEditor("t", st.target);
                TextField(T("Item"), st.text, T("in the bag; the player when no target"));
                break;
            default: break;
        }
        ImGui::SliderFloat(T("Wait first"), &st.delay, 0.0f, 30.0f, st.delay > 0.0f ? "%.1f s" : T("no"));
        ImGui::PopItemWidth();
        ImGui::Unindent(10.0f);
        ImGui::Separator();
        ImGui::PopID();
    }
    if (removeStep >= 0) steps.erase(steps.begin() + removeStep);
    if (ImGui::SmallButton((std::string(ICON_PLUS " ") + T("Add action")).c_str())) { steps.push_back({}); steps.back().value = 3.0f; }
    ImGui::PopID();
    return steps.size() != before;
}

void Editor::DetailsRules(Entity e) {
    SectionTitle(ICON_LIST_CHECK, T("Rules"), T("Simple game logic: when something happens, do something. No code needed."));
    auto* rc = e.TryGet<RulesComponent>();
    if (rc) {
        int removeRule = -1;
        for (size_t ri = 0; ri < rc->rules.size(); ++ri) {
            Rule& r = rc->rules[ri];
            ImGui::PushID((int)ri);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.13f, 0.15f, 0.18f, 1.0f));
            ImGui::BeginChild("##rule", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.45f, 0.75f, 1.0f, 1.0f));
            ImGui::TextUnformatted(T("WHEN"));
            ImGui::PopStyleColor();
            ImGui::SameLine();
            int trig = (int)r.trigger;
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 34);
            if (ImGui::BeginCombo("##when", T(kTriggerNames[glm::clamp(trig, 0, (int)RuleTrigger::Count - 1)]))) {
                for (int i = 0; i < (int)RuleTrigger::Count; ++i) if (ImGui::Selectable(T(kTriggerNames[i]), i == trig)) r.trigger = (RuleTrigger)i;
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(ICON_TRASH)) removeRule = (int)ri;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Delete rule"));
            ImGui::PushItemWidth(-150.0f);
            switch (r.trigger) {
                case RuleTrigger::PlayerInteracts:
                    TextField(T("Prompt"), r.arg, "E   Open");
                    ImGui::SliderFloat(T("Distance"), &r.value, 0.5f, 15.0f, "%.1f m");
                    break;
                case RuleTrigger::KeyPressed: TextField(T("Key"), r.arg, "G, Space, 1, F2..."); break;
                case RuleTrigger::EveryNSeconds: case RuleTrigger::AfterNSeconds:
                    ImGui::DragFloat(T("Seconds"), &r.value, 0.1f, 0.05f, 3600.0f, "%.1f s");
                    break;
                case RuleTrigger::ScoreReaches: { int v = (int)r.value; if (ImGui::DragInt(T("Score"), &v, 0.2f, 0, 100000)) r.value = (float)v; break; }
                case RuleTrigger::StatEmpty: TextField(T("Stat"), r.arg, T("Hunger (empty = any)")); break;
                case RuleTrigger::StatBelow:
                    TextField(T("Stat"), r.arg, "Health, Hunger...");
                    ImGui::DragFloat(T("Below"), &r.value, 0.5f, -100000.0f, 100000.0f);
                    break;
                case RuleTrigger::NewDay: TextField(T("Season"), r.arg, T("empty = every day; a season = its first day")); break;
                case RuleTrigger::TimeReaches: ImGui::SliderFloat(T("Hour"), &r.value, 0.0f, 24.0f, "%.1f h"); break;
                case RuleTrigger::ActionDone: TextField(T("Action"), r.arg, T("empty = any")); break;
                case RuleTrigger::ItemUsed: TextField(T("Item"), r.arg, T("empty = any")); break;
                case RuleTrigger::LevelUp: TextField(T("Level"), r.arg, T("empty = every level")); break;
                case RuleTrigger::GetsHit: TextField(T("Damage type"), r.arg, T("empty = any")); break;
                case RuleTrigger::Grows: TextField(T("Stage"), r.arg, T("empty = any, ripe, or a number")); break;
                case RuleTrigger::ChangesForm: TextField(T("Form"), r.arg, T("empty = any")); break;
                case RuleTrigger::PlayerTouches: case RuleTrigger::AnythingTouches: case RuleTrigger::PlayerLeaves: {
                    bool trigger = (e.Has<BoxColliderComponent>() && e.Get<BoxColliderComponent>().isTrigger) ||
                                   (e.Has<SphereColliderComponent>() && e.Get<SphereColliderComponent>().isTrigger);
                    bool solid = e.Has<BoxColliderComponent>() || e.Has<SphereColliderComponent>() || e.Has<ShapeComponent>();
                    if (!trigger && !solid) {
                        ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", T("Needs an area to touch."));
                        ImGui::SameLine();
                        if (ImGui::SmallButton(T("Add a touch zone"))) { auto& b = e.Add<BoxColliderComponent>(); b.isTrigger = true; }
                    }
                    break;
                }
                case RuleTrigger::Dies:
                    if (!e.Has<HealthComponent>()) {
                        ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", T("Needs health."));
                        ImGui::SameLine();
                        if (ImGui::SmallButton(T("Add health"))) e.Add<HealthComponent>();
                    }
                    break;
                default: break;
            }
            ImGui::Checkbox(T("Only once"), &r.once);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1);
            TextField("##req", r.requires, T("Only if the player has... (item)"));
            ImGui::PopItemWidth();
            // actions
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.9f, 0.5f, 1.0f));
            ImGui::TextUnformatted(T("DO"));
            ImGui::PopStyleColor();
            StepsEditor("##steps", r.steps);
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopID();
        }
        if (removeRule >= 0) { rc->rules.erase(rc->rules.begin() + removeRule); Snapshot(); }
    }
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add rule")).c_str(), {-1, 28})) {
        auto& r = e.GetOrAdd<RulesComponent>().rules.emplace_back();
        r.trigger = e.Has<BoxColliderComponent>() || e.Has<SphereColliderComponent>() ? RuleTrigger::PlayerTouches : RuleTrigger::GameStart;
        RuleStep st;
        st.action = RuleAction::ShowMessage;
        st.text = "Hello!";
        st.value = 3.0f;
        r.steps.push_back(st);
        Snapshot();
    }
}

// --------------------------------------------------------------------- shape ---
void Editor::ShapePicker(Entity e) {
    if (!ImGui::BeginPopup("##shapes")) return;
    for (auto& [id, entry] : ShapeRegistry::All()) {
        std::string label = std::string(BehaviourIcon(entry.info.icon)) + "  " + T(entry.info.name);
        if (ImGui::Selectable(label.c_str())) {
            auto& sh = e.GetOrAdd<ShapeComponent>();
            if (sh.type != id) sh.params.num.clear();
            sh.type = id;
            sh.dirty = true;
            Snapshot();
        }
        if (ImGui::IsItemHovered() && !entry.info.description.empty()) ImGui::SetTooltip("%s", T(entry.info.description));
    }
    ImGui::EndPopup();
}

void Editor::DetailsShape(Entity e) {
    auto* sh = e.TryGet<ShapeComponent>();
    if (!sh) return;
    const BehaviourInfo* info = ShapeRegistry::Info(sh->type);
    SectionTitle(ICON_SHAPES, T("Shape"), T("This model is generated from these settings: change anything."));
    if (ImGui::Button((std::string(info ? BehaviourIcon(info->icon) : ICON_CUBE) + "  " + (info ? T(info->name) : sh->type.c_str()) + "  " ICON_ARROW_DOWN).c_str()))
        ImGui::OpenPopup("##shapes");
    ShapePicker(e);
    ImGui::SameLine();
    ImGui::Checkbox(T("Solid"), &sh->collision);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Characters and cars collide with it."));
    if (!info) return;
    if (!info->description.empty()) ImGui::TextDisabled("%s", T(info->description));
    ImGui::PushItemWidth(-150.0f);
    bool changed = false;
    for (auto& p : info->params) changed |= ParamEditor(p, sh->params);
    ImGui::PopItemWidth();
    if (changed) sh->dirty = true;
    if (ImGui::SmallButton((std::string(ICON_ROTATE_LEFT " ") + T("Reset to defaults")).c_str())) { sh->params.num.clear(); sh->dirty = true; Snapshot(); }
}

// ---------------------------------------------------------------- components ---
void Editor::DetailsComponents(Entity e) {
    static std::vector<std::string> textures, sounds, meshes;
    static float refresh = 0.0f;
    if ((refresh -= ImGui::GetIO().DeltaTime) <= 0.0f) {
        textures = ListAssets("textures", {".png", ".jpg", ".jpeg", ".tga", ".bmp"});
        sounds = ListAssets("sounds", {".wav", ".mp3", ".ogg", ".flac"});
        meshes.clear();
        for (auto& m : Assets::MeshNames()) if (!ShapeRegistry::IsShape(m)) meshes.push_back(m);
        for (auto& m : ListAssets("models", {".obj", ".gltf", ".glb", ".fbx"})) if (std::find(meshes.begin(), meshes.end(), m) == meshes.end()) meshes.push_back(m);
        refresh = 2.0f;
    }
    ImGui::PushItemWidth(-150.0f);

    ComponentSection<HealthComponent>(e, ICON_HEART, T("Health"), [&](HealthComponent& c) {
        ImGui::DragFloat(T("Health"), &c.maxHp, 1.0f, 1.0f, 100000.0f, "%.0f");
        if (m_state == State::Edit) c.hp = c.maxHp;
        else ImGui::ProgressBar(c.hp / std::max(c.maxHp, 1.0f), {-1, 0});
        ImGui::Checkbox(T("Removed when it dies"), &c.destroyOnDeath);
        ImGui::DragInt(T("Points when it dies"), &c.scoreOnDeath, 0.2f, 0, 100000);
        if (ImGui::BeginCombo(T("Death effect"), c.deathEffect.c_str())) {
            for (auto& p : ParticlePresets()) if (ImGui::Selectable(p.c_str(), p == c.deathEffect)) c.deathEffect = p;
            ImGui::EndCombo();
        }
        ImGui::SliderFloat(T("Invulnerable after a hit"), &c.invulnerableTime, 0.0f, 3.0f, "%.1f s");
        if (e.Get<TagComponent>().tag == "Player") ComboT(T("When the player dies"), &c.onDeath, {"Respawn at the last checkpoint", "Game over"});
    });
    auto StyleControls = [&](MeshRendererComponent& c) {
        // this object's own style (3.7)
        int sh = c.unlit ? 2 : c.shading;
        if (ComboT(T("Shading"), &sh, {"Realistic", "Toon", "Flat (no light)"})) { c.shading = sh; c.unlit = sh == 2; }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Toon: the light in a few flat steps, like a cartoon. Flat: its colour as it is, no light or shadow."));
        if (c.shading == 1) ImGui::SliderInt(T("Light steps"), &c.toonBands, 2, 8);
        ImGui::SliderFloat(T("Rim light"), &c.rim, 0.0f, 2.0f, c.rim <= 0.0f ? T("None") : "%.2f");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("A glow along its edges: heroes stand out, ghosts and magic look alive."));
        if (c.rim > 0.0f) ImGui::ColorEdit3(T("Rim colour"), glm::value_ptr(c.rimColor), ImGuiColorEditFlags_NoInputs);
        ImGui::SliderFloat(T("Outline"), &c.outline, 0.0f, 8.0f, c.outline <= 0.0f ? T("None") : "%.1f px");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("An ink line around the object, the same width at any distance. For characters, things to pick up, cartoons."));
        if (c.outline > 0.0f) ImGui::ColorEdit3(T("Outline colour"), glm::value_ptr(c.outlineColor), ImGuiColorEditFlags_NoInputs);
    };
    ComponentSection<MeshRendererComponent>(e, ICON_PALETTE, T("Looks"), [&](MeshRendererComponent& c) {
        if (e.Has<ShapeComponent>()) {
            ImGui::ColorEdit4(T("Tint"), glm::value_ptr(c.color));
            StyleControls(c);
            ImGui::Checkbox(T("Casts shadows"), &c.castShadows);
            return;
        }
        if (ImGui::BeginCombo(T("Model"), c.mesh.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (auto& m : meshes) if (ImGui::Selectable(m.c_str(), m == c.mesh)) c.mesh = m;
            ImGui::EndCombo();
        }
        if (ImGui::BeginDragDropTarget()) {
            if (auto* p = ImGui::AcceptDragDropPayload("EMBER_ASSET")) c.mesh = (const char*)p->Data;
            ImGui::EndDragDropTarget();
        }
        Model* model = Assets::GetModel(c.mesh);
        bool hasOwn = model && model->materials.size() > 0 && c.mesh != "Cube" && c.mesh != "Sphere" && c.mesh != "Plane" &&
                      c.mesh != "Quad" && c.mesh != "Cylinder" && c.mesh != "Arch" && c.mesh != "Stairs";
        if (hasOwn) ImGui::Checkbox(T("Use the model's materials"), &c.useModelMaterials);
        ImGui::ColorEdit4(T("Colour"), glm::value_ptr(c.color));
        if (!hasOwn || !c.useModelMaterials) {
            AssetCombo(T("Texture"), c.texture, textures);
            AssetCombo(T("Normal map"), c.normalMap, textures);
            ImGui::SliderFloat(T("Metallic"), &c.metallic, 0.0f, 1.0f);
            ImGui::SliderFloat(T("Roughness"), &c.roughness, 0.02f, 1.0f);
            ImGui::Checkbox(T("Textures follow the world"), &c.triplanar);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Scaled blocks never look stretched."));
            if (c.triplanar) ImGui::DragFloat(T("Texture scale"), &c.triplanarScale, 0.005f, 0.01f, 10.0f);
            else ImGui::DragFloat2(T("Tiling"), glm::value_ptr(c.tiling), 0.05f, 0.01f, 1000.0f);
            ImGui::SliderFloat(T("Moss"), &c.moss, 0.0f, 1.0f);
            if (ImGui::TreeNode(T("More"))) {
                AssetCombo(T("ORM map"), c.ormMap, textures);
                ImGui::SliderFloat(T("Normal strength"), &c.normalStrength, 0.0f, 2.0f);
                ImGui::SliderFloat(T("Alpha cutoff"), &c.alphaCutoff, 0.0f, 1.0f);
                ImGui::SliderFloat(T("Wind sway"), &c.wind, 0.0f, 1.0f);
                ImGui::SliderFloat(T("Translucency"), &c.translucency, 0.0f, 1.0f);
                ImGui::Checkbox(T("Double sided"), &c.doubleSided);
                ImGui::TreePop();
            }
        }
        ImGui::ColorEdit3(T("Glow"), glm::value_ptr(c.emissive), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
        StyleControls(c);
        ImGui::Checkbox(T("Casts shadows"), &c.castShadows);
        ComboT(T("Model faces"), &c.front, {"Automatic", "-Z (Ember)", "+Z (glTF / Blender)"});
        {
            static const char* kSurfaces[] = {"", "Grass", "Dirt", "Stone", "Wood", "Water", "Sand", "Snow", "Metal", "Mud"};
            [[maybe_unused]] const char* kSurfaceTexts[] = {T("Grass"), T("Dirt"), T("Stone"), T("Wood"), T("Water"), T("Sand"), T("Snow"), T("Metal"), T("Mud")};
            if (ImGui::BeginCombo(T("Footsteps sound like"), c.surface.empty() ? T("(the level's default)") : T(c.surface.c_str()))) {
                for (const char* s : kSurfaces)
                    if (ImGui::Selectable(*s ? T(s) : T("(the level's default)"), c.surface == s)) c.surface = s;
                ImGui::EndCombo();
            }
        }
        if (model && model->meshes.size() > 1 && ImGui::TreeNode(T("Parts"))) {
            ImGui::TextDisabled("%s", T("Untick a part to hide it (spare weapons, a second hat). Worn items can show them again."));
            std::vector<std::string> seen;
            for (auto& sm : model->meshes) {
                if (sm.node < 0 || sm.node >= (int)model->nodes.size()) continue;
                const std::string& n = model->nodes[sm.node].name;
                if (std::find(seen.begin(), seen.end(), n) != seen.end()) continue;
                seen.push_back(n);
                auto it = std::find(c.hiddenParts.begin(), c.hiddenParts.end(), n);
                bool shown = it == c.hiddenParts.end();
                if (ImGui::Checkbox(n.c_str(), &shown)) {
                    if (shown) c.hiddenParts.erase(it); else c.hiddenParts.push_back(n);
                }
            }
            ImGui::TreePop();
        }
        if (model && !model->clips.empty() && !e.Has<AnimatorComponent>()) {
            ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s %zu", T("Animations in this model:"), model->clips.size());
            if (ImGui::Button(T("Add Animator"))) e.Add<AnimatorComponent>();
        }
    });
    ComponentSection<AnimatorComponent>(e, ICON_PERSON_RUNNING, T("Animation"), [&](AnimatorComponent& c) {
        Model* model = e.Has<MeshRendererComponent>() ? Assets::GetModel(e.Get<MeshRendererComponent>().mesh) : nullptr;
        if (!model || model->clips.empty()) { ImGui::TextDisabled("%s", T("The model has no animations.")); return; }
        if (ImGui::BeginCombo(T("Clip"), c.clip.empty() ? model->clips[0].name.c_str() : c.clip.c_str())) {
            for (auto& clip : model->clips) if (ImGui::Selectable(clip.name.c_str(), clip.name == c.clip)) c.clip = clip.name;
            ImGui::EndCombo();
        }
        ImGui::SliderFloat(T("Speed"), &c.speed, 0.0f, 3.0f);
        ImGui::SliderFloat(T("Blend time"), &c.blendTime, 0.0f, 1.0f);
        ImGui::Checkbox(T("Loop"), &c.loop); ImGui::SameLine();
        ImGui::Checkbox(T("Playing"), &c.playing); ImGui::SameLine();
        ImGui::Checkbox(T("In place"), &c.inPlace);
        if (ImGui::TreeNode(T("Clip names"))) {
            ImGui::TextWrapped("%s", T("The systems ask for these names: characters walking and running, enemies attacking, abilities, rules and scripts. "
                                       "Pick which clip of this model plays for each. Automatic: a clip with that word in its name."));
            static const char* kNames[] = {"Idle", "Walk", "Run", "Jump", "Fall", "Attack", "Punch", "Kick", "Hit", "Die",
                                           "Talk", "Sit", "Use", "Crouch", "Swim", "Wave", "Survey"};
            [[maybe_unused]] const char* kNameTexts[] = {T("Idle"), T("Walk"), T("Run"), T("Jump"), T("Fall"), T("Attack"), T("Punch"), T("Kick"), T("Hit"),
                                                         T("Die"), T("Talk"), T("Sit"), T("Use"), T("Crouch"), T("Swim"), T("Wave"), T("Survey")};
            std::vector<std::string> names(std::begin(kNames), std::end(kNames));
            for (auto& [from, to] : c.clipMap)   // your own names ("Cast", "Dance"...)
                if (std::find(names.begin(), names.end(), from) == names.end()) names.push_back(from);
            std::string removeName;
            for (auto& n : names) {
                ImGui::PushID(n.c_str());
                auto it = std::find_if(c.clipMap.begin(), c.clipMap.end(), [&](auto& p) { return p.first == n; });
                int found = model->FindClip(n, c.clipMap);
                std::string shown = it != c.clipMap.end() ? it->second
                                  : found >= 0 ? std::string(T("automatic")) + ": " + model->clips[found].name : std::string(T("(none)"));
                bool custom = std::find(std::begin(kNames), std::end(kNames), n) == std::end(kNames);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 150.0f);
                if (ImGui::BeginCombo(custom ? n.c_str() : T(n.c_str()), shown.c_str())) {
                    if (ImGui::Selectable(T("Automatic"), it == c.clipMap.end())) { if (it != c.clipMap.end()) c.clipMap.erase(it); it = c.clipMap.end(); }
                    for (auto& clip : model->clips)
                        if (ImGui::Selectable(clip.name.c_str(), it != c.clipMap.end() && it->second == clip.name)) {
                            if (it != c.clipMap.end()) it->second = clip.name; else c.clipMap.push_back({n, clip.name});
                            it = c.clipMap.end();
                        }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(found < 0);
                if (ImGui::SmallButton(ICON_PLAY)) { c.clip = n; c.playing = true; c.loop = true; }
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", T("Play it here"));
                ImGui::EndDisabled();
                if (found >= 0) { ImGui::SameLine(); ImGui::TextDisabled("%.1fs", model->clips[found].duration); }
                if (custom) { ImGui::SameLine(); if (ImGui::SmallButton(ICON_XMARK)) removeName = n; }
                ImGui::PopID();
            }
            if (!removeName.empty())
                c.clipMap.erase(std::remove_if(c.clipMap.begin(), c.clipMap.end(), [&](auto& p) { return p.first == removeName; }), c.clipMap.end());
            static char custom[48] = "";
            ImGui::SetNextItemWidth(160.0f);
            ImGui::InputTextWithHint("##newname", T("Your own name"), custom, sizeof(custom));
            ImGui::SameLine();
            ImGui::BeginDisabled(!custom[0] || model->clips.empty());
            if (ImGui::Button(T("Add a name"))) { c.clipMap.push_back({custom, model->clips[0].name}); custom[0] = 0; }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", T("A name of your own (Cast, Dance...) for abilities, rules and Lua scripts to play."));
            ImGui::TreePop();
        }
    });
    ComponentSection<SpriteRendererComponent>(e, ICON_IMAGE, T("Sprite (2D)"), [&](SpriteRendererComponent& c) {
        ImGui::ColorEdit4(T("Colour"), glm::value_ptr(c.color));
        AssetCombo(T("Texture"), c.texture, textures);
        ImGui::DragInt(T("Draw order"), &c.order, 0.1f);
        ImGui::Checkbox(T("Flip X"), &c.flipX);
        ImGui::SameLine();
        ImGui::Checkbox(T("Pixel art"), &c.pixelArt);
        ImGui::DragFloat4(T("UV rect"), glm::value_ptr(c.uvRect), 0.01f);
    });
    ComponentSection<HairComponent>(e, ICON_FEATHER, T("Hair"), [&](HairComponent& c) {
        ComboT(T("Style"), &c.style, {"Short", "Long", "Ponytail", "Mohawk"});
        ImGui::ColorEdit3(T("Colour"), glm::value_ptr(c.color));
        ImGui::SliderInt(T("Strands"), &c.strands, 10, 400);
        ImGui::SliderFloat(T("Length"), &c.length, 0.04f, 0.8f, "%.2f m");
        ImGui::SliderFloat(T("Thickness"), &c.width, 0.003f, 0.04f, "%.3f");
        ImGui::SliderFloat(T("Stiffness"), &c.stiffness, 0.0f, 1.0f);
        if (ImGui::TreeNode(T("Head"))) {
            TextField(T("Bone"), c.bone);
            ImGui::DragFloat3(T("Offset"), glm::value_ptr(c.offset), 0.005f);
            ImGui::SliderFloat(T("Head size"), &c.radius, 0.05f, 0.3f);
            ImGui::TreePop();
        }
    });
    ComponentSection<ClothComponent>(e, ICON_FLAG, T("Cloth"), [&](ClothComponent& c) {
        ImGui::DragFloat(T("Width"), &c.width, 0.05f, 0.2f, 30.0f);
        ImGui::DragFloat(T("Height"), &c.height, 0.05f, 0.2f, 30.0f);
        ComboT(T("Held by"), &c.pin, {"Top edge (curtain)", "Top corners", "Left edge (flag)", "Four corners (awning)"});
        ImGui::ColorEdit4(T("Colour"), glm::value_ptr(c.color));
        AssetCombo(T("Texture"), c.texture, textures);
        ImGui::SliderFloat(T("Stiffness"), &c.stiffness, 0.1f, 1.0f);
        ImGui::SliderFloat(T("Wind"), &c.wind, 0.0f, 3.0f);
        ImGui::SliderFloat(T("Gravity"), &c.gravity, 0.0f, 2.0f);
        ImGui::Checkbox(T("Pushed by the player"), &c.collidePlayer);
        ImGui::SliderInt(T("Detail X"), &c.columns, 4, 40);
        ImGui::SliderInt(T("Detail Y"), &c.rows, 4, 40);
    });
    ComponentSection<FlammableComponent>(e, ICON_FIRE_FLAME_CURVED, T("Flammable"), [&](FlammableComponent& c) {
        ImGui::Checkbox(T("Burning at the start"), &c.burning);
        ImGui::DragFloat(T("Burns for"), &c.burnTime, 0.2f, 1.0f, 600.0f, "%.0f s");
        ImGui::DragFloat(T("Spreads up to"), &c.spreadRadius, 0.1f, 0.0f, 30.0f, "%.1f m");
        ImGui::DragFloat(T("Catches fire after"), &c.catchTime, 0.1f, 0.1f, 30.0f, "%.1f s");
        ImGui::DragFloat(T("Damage per second"), &c.damage, 0.5f, 0.0f, 500.0f);
        ImGui::Checkbox(T("Disappears when burnt"), &c.destroyWhenBurnt);
        if (m_state == State::Play && ImGui::Button(T("Set on fire now"))) m_scene->Ignite(e);
    });
    ComponentSection<ParticleEmitterComponent>(e, ICON_WAND_MAGIC_SPARKLES, T("Particles"), [&](ParticleEmitterComponent& c) {
        if (ImGui::BeginCombo(T("Effect"), c.preset.c_str())) {
            for (auto& p : ParticlePresets()) if (ImGui::Selectable(p.c_str(), p == c.preset)) ApplyParticlePreset(c, p);
            ImGui::EndCombo();
        }
        ImGui::Checkbox(T("Emitting"), &c.emitting); ImGui::SameLine();
        ImGui::Checkbox(T("Loop"), &c.loop); ImGui::SameLine();
        ImGui::Checkbox(T("Glow"), &c.additive);
        ImGui::DragFloat(T("Amount per second"), &c.rate, 0.5f, 0.0f, 5000.0f);
        ImGui::DragFloat3(T("Area"), glm::value_ptr(c.spawnBox), 0.05f, 0.0f, 100.0f);
        ImGui::DragFloat(T("Size"), &c.startSize, 0.01f, 0.0f, 50.0f);
        ImGui::ColorEdit4(T("Colour"), glm::value_ptr(c.startColor));
        if (ImGui::TreeNode(T("More"))) {
            AssetCombo(T("Texture"), c.texture, textures);
            ImGui::DragInt(T("Burst"), &c.burst, 1.0f, 0, 2000);
            ImGui::DragFloat(T("Lifetime"), &c.lifetime, 0.05f, 0.05f, 60.0f);
            ImGui::DragFloat(T("Speed"), &c.speed, 0.05f, 0.0f, 100.0f);
            ImGui::DragFloat3(T("Direction"), glm::value_ptr(c.direction), 0.01f, -1.0f, 1.0f);
            ImGui::SliderFloat(T("Spread"), &c.spread, 0.0f, 180.0f);
            ImGui::DragFloat(T("Gravity"), &c.gravity, 0.01f, -2.0f, 2.0f);
            ImGui::DragFloat(T("Drag"), &c.drag, 0.01f, 0.0f, 10.0f);
            ImGui::DragFloat(T("End size"), &c.endSize, 0.01f, 0.0f, 50.0f);
            ImGui::ColorEdit4(T("End colour"), glm::value_ptr(c.endColor));
            ImGui::DragFloat(T("Spin"), &c.spin, 1.0f, 0.0f, 720.0f);
            ImGui::SliderFloat(T("Wind"), &c.wind, 0.0f, 2.0f);
            ImGui::SliderFloat(T("Streaks"), &c.stretch, 0.0f, 3.0f);
            ImGui::Checkbox(T("Lit by the sun"), &c.lit);
            ImGui::DragInt(T("Max particles"), &c.maxParticles, 5.0f, 1, 20000);
            ImGui::TreePop();
        }
    });
    ComponentSection<PointLightComponent>(e, ICON_LIGHTBULB, T("Light"), [](PointLightComponent& c) {
        ImGui::ColorEdit3(T("Colour"), glm::value_ptr(c.color));
        ImGui::DragFloat(T("Brightness"), &c.intensity, 0.05f, 0.0f, 50.0f);
        ImGui::DragFloat(T("Range"), &c.range, 0.1f, 0.1f, 200.0f, "%.1f m");
        ImGui::Checkbox(T("Falls off as real light"), &c.real);
        ImGui::SliderFloat(T("Size of the lamp"), &c.size, 0.01f, 1.0f, "%.2f m");
        ImGui::SliderFloat(T("Seen in the air"), &c.air, 0.0f, 4.0f, "%.2f");
        ImGui::Checkbox(T("Only at night"), &c.nightOnly);
        bool cone = c.cone > 0.0f;
        if (ImGui::Checkbox(T("A cone of light"), &cone)) c.cone = cone ? 70.0f : 0.0f;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Flashlights, ceiling lamps, headlights: light in one direction instead of all around."));
        if (cone) {
            ImGui::SliderFloat(T("Cone width"), &c.cone, 5.0f, 175.0f, "%.0f deg");
            ImGui::Checkbox(T("Points straight down"), &c.down);
            ImGui::Checkbox(T("Casts shadows indoors"), &c.shadows);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("When the sun gives no light (its strength is 0), the 16 closest lamps with this on cast shadows."));
            ImGui::SliderFloat(T("Light that bounces back"), &c.bounce, 0.0f, 1.0f, "%.2f");
        }
    });
    ComponentSection<RigidBodyComponent>(e, ICON_ARROWS_UP_DOWN_LEFT_RIGHT, T("Physics"), [&](RigidBodyComponent& c) {
        int type = (int)c.type;
        if (ComboT(T("Moves"), &type, {"Never (static)", "With physics (falls, gets pushed)", "Only by its behaviours (kinematic)"})) c.type = (BodyType)type;
        if (c.type == BodyType::Dynamic) {
            ImGui::DragFloat(T("Mass"), &c.mass, 0.05f, 0.01f, 1000.0f, "%.2f kg");
            bool tumble = !c.freezeRotation;
            if (ImGui::Checkbox(T("Tumbles"), &tumble)) c.freezeRotation = !tumble;
            ImGui::SliderFloat(T("Bounciness"), &c.restitution, 0.0f, 1.0f);
            ImGui::SliderFloat(T("Friction"), &c.friction, 0.0f, 1.0f);
            ImGui::DragFloat(T("Floats in water"), &c.buoyancy, 0.01f, 0.0f, 3.0f);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Above 1 floats, below 1 sinks, 0 ignores water."));
        }
        if (ImGui::TreeNode(T("More"))) {
            ImGui::DragFloat(T("Gravity scale"), &c.gravityScale, 0.05f);
            ImGui::DragFloat(T("Air drag"), &c.linearDrag, 0.01f, 0.0f, 50.0f);
            ImGui::DragFloat(T("Step height"), &c.stepHeight, 0.01f, 0.0f, 1.0f);
            ImGui::Checkbox(T("Lock Z (2D)"), &c.lockZ);
            ImGui::TreePop();
        }
    });
    ComponentSection<BoxColliderComponent>(e, ICON_VECTOR_SQUARE, T("Box collider"), [](BoxColliderComponent& c) {
        ImGui::Checkbox(T("Touch zone only (not solid)"), &c.isTrigger);
        ImGui::DragFloat3(T("Half size"), glm::value_ptr(c.halfExtents), 0.01f, 0.0f, 1000.0f);
        ImGui::DragFloat3(T("Offset"), glm::value_ptr(c.offset), 0.01f);
    });
    ComponentSection<SphereColliderComponent>(e, ICON_CIRCLE, T("Sphere collider"), [](SphereColliderComponent& c) {
        ImGui::Checkbox(T("Touch zone only (not solid)"), &c.isTrigger);
        ImGui::DragFloat(T("Radius"), &c.radius, 0.01f, 0.0f, 1000.0f);
        ImGui::DragFloat3(T("Offset"), glm::value_ptr(c.offset), 0.01f);
    });
    ComponentSection<DestructibleComponent>(e, ICON_BURST, T("Breakable"), [&](DestructibleComponent& c) {
        ImGui::SliderInt(T("Pieces per side"), &c.pieces, 1, 6);
        ImGui::DragFloat(T("Break force"), &c.force, 0.1f, 0.0f, 50.0f);
        ImGui::DragFloat(T("Debris lasts"), &c.debrisLifetime, 0.5f, 1.0f, 120.0f, "%.0f s");
        ImGui::Checkbox(T("Dust"), &c.dust); ImGui::SameLine();
        ImGui::Checkbox(T("Breaks on impact"), &c.breakOnImpact);
        if (c.breakOnImpact) ImGui::DragFloat(T("Impact speed"), &c.impactSpeed, 0.1f, 0.5f, 100.0f);
        AssetCombo(T("Sound"), c.sound, sounds);
        if (m_state == State::Play && ImGui::Button(T("Break now"))) m_scene->Break(e, e.Transform().position + glm::vec3(0, 0.5f, 1), c.force);
    });
    ComponentSection<WaterComponent>(e, ICON_WATER, T("Water"), [](WaterComponent& c) {
        ImGui::Checkbox(T("Ocean (endless, waves)"), &c.ocean);
        ImGui::ColorEdit3(T("Shallow colour"), glm::value_ptr(c.shallowColor));
        ImGui::ColorEdit3(T("Deep colour"), glm::value_ptr(c.deepColor));
        ImGui::DragFloat(T("Clarity"), &c.clarity, 0.05f, 0.05f, 50.0f, "%.1f m");
        ImGui::SliderFloat(T("Ripples"), &c.waveStrength, 0.0f, 3.0f);
        if (c.ocean) {
            ImGui::SliderFloat(T("Wave height"), &c.waveHeight, 0.0f, 4.0f, "%.2f m");
            ImGui::SliderFloat(T("Wave length"), &c.waveLength, 2.0f, 80.0f, "%.0f m");
        }
    });
    ComponentSection<TerrainComponent>(e, ICON_MOUNTAIN_SUN, T("Terrain"), [&](TerrainComponent& c) {
        ImGui::TextWrapped("%s", T("Endless landscape. Shape it with the sculpt brush (toolbar) or with these settings."));
        if (ImGui::Button((std::string(ICON_PAINTBRUSH "  ") + T("Sculpt with the brush")).c_str(), {-1, 26})) m_gizmoOp = ToolSculpt;
        int seed = (int)c.seed;
        if (ImGui::DragInt(T("Seed"), &seed, 1.0f, 0, 1000000)) c.seed = (uint32_t)seed;
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_DICE)) c.seed = (uint32_t)(rand() % 100000);
        ImGui::DragFloat(T("Mountains height"), &c.heightScale, 0.2f, 0.0f, 400.0f, "%.0f m");
        ImGui::DragFloat(T("Hill size"), &c.frequency, 0.0001f, 0.0005f, 0.05f, "%.4f");
        ImGui::SliderInt(T("Detail"), &c.octaves, 1, 8);
        ImGui::SliderInt(T("Detailed area (chunks)"), &c.viewChunks, 1, 16);
        ImGui::SeparatorText(T("Island and sea"));
        ImGui::DragFloat(T("Island radius"), &c.islandRadius, 5.0f, 0.0f, 20000.0f, c.islandRadius > 0 ? "%.0f m" : T("endless land"));
        if (c.islandRadius > 0.0f) ImGui::DragFloat2(T("Island centre"), glm::value_ptr(c.islandCenter), 1.0f);
        bool sea = c.seaLevel > -500.0f;
        if (ImGui::Checkbox(T("Sea (beaches)"), &sea)) c.seaLevel = sea ? 0.0f : -1000.0f;
        if (sea) ImGui::DragFloat(T("Sea level"), &c.seaLevel, 0.05f, -200.0f, 200.0f, "%.1f m");
        ImGui::DragFloat(T("Snow above"), &c.snowHeight, 0.5f, 0.0f, 2000.0f, c.snowHeight > 0 ? "%.0f m" : T("no snow"));
        ImGui::SeparatorText(T("Flat area (towns)"));
        ImGui::DragFloat2(T("Flat centre"), glm::value_ptr(c.flatCenter), 0.5f);
        ImGui::DragFloat(T("Flat radius"), &c.flatRadius, 0.5f, 0.0f, 2000.0f);
        ImGui::DragFloat(T("Flat height"), &c.flatHeight, 0.05f);
        ImGui::SeparatorText(T("Plants"));
        ImGui::SliderFloat(T("Grass"), &c.grassDensity, 0.0f, 1.0f);
        ImGui::SliderFloat(T("Trees"), &c.treeDensity, 0.0f, 1.0f);
        ComboT(T("Forest"), &c.forest, {"Leafy trees", "Mixed", "Pines and firs"});
        ImGui::SliderFloat(T("Rocks"), &c.rockDensity, 0.0f, 1.0f);
        ImGui::SliderFloat(T("Ferns"), &c.fernDensity, 0.0f, 1.0f);
        ImGui::SliderFloat(T("Bushes"), &c.bushDensity, 0.0f, 1.0f);
        ImGui::ColorEdit3(T("Grass base"), glm::value_ptr(c.grassColorBase));
        ImGui::ColorEdit3(T("Grass tips"), glm::value_ptr(c.grassColorTip));
        ImGui::SliderFloat(T("Grass height"), &c.grassHeight, 0.1f, 2.0f);
        ImGui::ColorEdit3(T("Tint"), glm::value_ptr(c.tint));
        if (ImGui::TreeNode(T("Pond"))) {
            ImGui::DragFloat2(T("Pond centre"), glm::value_ptr(c.pondCenter), 0.1f);
            ImGui::DragFloat(T("Pond radius"), &c.pondRadius, 0.1f, 0.0f, 200.0f);
            ImGui::DragFloat(T("Pond depth"), &c.pondDepth, 0.05f, 0.0f, 30.0f);
            ImGui::TreePop();
        }
        if (c.edits && !c.edits->tiles.empty() && ImGui::Button(T("Remove all sculpting"))) { c.edits.reset(); Snapshot(); }
    });
    ComponentSection<CameraComponent>(e, ICON_CAMERA, T("Camera"), [](CameraComponent& c) {
        ImGui::Checkbox(T("Main camera"), &c.primary);
        ImGui::SameLine();
        ImGui::Checkbox(T("2D"), &c.orthographic);
        if (c.orthographic) ImGui::DragFloat(T("View size"), &c.orthoSize, 0.1f, 0.1f, 1000.0f);
        else ImGui::SliderFloat(T("Field of view"), &c.fov, 10.0f, 120.0f);
        ImGui::SliderFloat(T("Depth of field"), &c.aperture, 0.0f, 3.0f);
        if (c.aperture > 0.0f) ImGui::DragFloat(T("Focus distance (0 = auto)"), &c.focusDistance, 0.1f, 0.0f, 500.0f);
        ImGui::DragFloat(T("Near"), &c.nearClip, 0.01f, 0.001f, 10.0f);
        ImGui::DragFloat(T("Far"), &c.farClip, 1.0f, 1.0f, 20000.0f);
    });
    ComponentSection<AudioSourceComponent>(e, ICON_VOLUME_HIGH, T("Sound"), [&](AudioSourceComponent& c) {
        // several files = a different one each time
        std::vector<std::string> files;
        {
            size_t a = 0;
            while (a < c.clip.size()) {
                size_t b = c.clip.find(';', a);
                if (b == std::string::npos) b = c.clip.size();
                std::string f = c.clip.substr(a, b - a);
                while (!f.empty() && f.front() == ' ') f.erase(f.begin());
                if (!f.empty()) files.push_back(f);
                a = b + 1;
            }
        }
        if (files.empty()) files.push_back("");
        int removeFile = -1;
        for (size_t i = 0; i < files.size(); ++i) {
            ImGui::PushID((int)i);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (files.size() > 1 ? 190.0f : 160.0f));
            AssetCombo(i == 0 ? T("Sound") : "##more", files[i], sounds);
            if (files.size() > 1) { ImGui::SameLine(); if (ImGui::SmallButton(ICON_XMARK)) removeFile = (int)i; }
            ImGui::PopID();
        }
        if (removeFile >= 0) files.erase(files.begin() + removeFile);
        if (ImGui::SmallButton((std::string(ICON_PLUS " ") + T("Another file (one at random each time)")).c_str())) files.push_back("");
        std::string joined;
        for (auto& f : files) if (!f.empty() || files.size() == 1) joined += (joined.empty() ? "" : ";") + f;
        c.clip = joined;
        ImGui::SliderFloat(T("Volume"), &c.volume, 0.0f, 1.0f);
        ComboT(T("Volume slider"), &c.group, {"Effects", "Music", "Ambience"});
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Which of the player's volume sliders (Settings > Sound) turns it up and down."));
        ImGui::Checkbox(T("Loop"), &c.loop);
        ImGui::SameLine();
        ImGui::Checkbox(T("Plays at the start"), &c.playOnStart);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Off: it waits for a rule (Play sound with this object as the target) or a script."));
        ImGui::Checkbox(T("From where it is (3D)"), &c.spatial);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Louder up close, quieter far away, from the left or the right: a waterfall, a fire, a radio."));
        if (c.spatial) ImGui::SliderFloat(T("Heard up to"), &c.range, 2.0f, 200.0f, "%.0f m");
        if (!c.loop) {
            bool repeat = c.repeatMax > 0.0f;
            if (ImGui::Checkbox(T("Again and again"), &repeat)) { c.repeatMin = repeat ? 6.0f : 0.0f; c.repeatMax = repeat ? 15.0f : 0.0f; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Plays again after a random wait: birds, an owl, a far bell, a dripping cave."));
            if (repeat) ImGui::DragFloatRange2(T("Every"), &c.repeatMin, &c.repeatMax, 0.2f, 0.5f, 600.0f, "%.1f s", "%.1f s");
            ImGui::SliderFloat(T("Pitch changes"), &c.pitchVariation, 0.0f, 0.3f, c.pitchVariation > 0.0f ? "%.2f" : T("no"));
        }
        if (ImGui::Button((std::string(ICON_PLAY " ") + T("Listen")).c_str()) && !files.empty()) Audio::Play(files[std::rand() % files.size()], c.volume);
    });
    ComponentSection<AttachComponent>(e, ICON_HAND, T("Held / attached"), [&](AttachComponent& c) {
        ImGui::TextWrapped("%s", T("Follows a bone of another object: a shovel in a hand, a lantern on a belt, a hat on a head."));
        if (ImGui::BeginCombo(T("Follows"), c.to.empty() ? T("(choose)") : c.to.c_str())) {
            m_scene->Each([&](Entity o) {
                if (o == e || !o.Has<MeshRendererComponent>()) return;
                const std::string& n = o.Get<TagComponent>().name;
                if (ImGui::Selectable(n.c_str(), n == c.to)) c.to = n;
            });
            ImGui::EndCombo();
        }
        Entity target = c.to.empty() ? Entity() : m_scene->FindByName(c.to);
        Model* tm = target && target.Has<MeshRendererComponent>() ? Assets::GetModel(target.Get<MeshRendererComponent>().mesh) : nullptr;
        if (ImGui::BeginCombo(T("Bone"), c.bone.empty() ? T("(the object itself)") : c.bone.c_str(), ImGuiComboFlags_HeightLarge)) {
            if (ImGui::Selectable(T("(the object itself)"), c.bone.empty())) c.bone.clear();
            if (tm) for (auto& n : tm->nodes) if (ImGui::Selectable(n.name.c_str(), n.name == c.bone)) c.bone = n.name;
            ImGui::EndCombo();
        }
        ImGui::DragFloat3(T("Offset"), glm::value_ptr(c.offset), 0.005f);
        ImGui::DragFloat3(T("Rotation"), glm::value_ptr(c.rotation), 0.5f);
        ImGui::DragFloat(T("Size"), &c.scale, 0.005f, 0.01f, 50.0f);
    });
    ComponentSection<DecalComponent>(e, ICON_SPRAY_CAN, T("Decal"), [&](DecalComponent& c) {
        AssetCombo(T("Texture"), c.texture, textures);
        ImGui::ColorEdit4(T("Colour"), glm::value_ptr(c.color));
        ImGui::SliderFloat(T("Roughness"), &c.roughness, 0.0f, 1.0f);
        ImGui::SliderFloat(T("Wet (puddle)"), &c.wetness, 0.0f, 1.0f);
    });
    ComponentSection<CinematicComponent>(e, ICON_CLAPPERBOARD, T("Cinematic"), [&](CinematicComponent& c) {
        ImGui::Text("%zu %s, %.1f s", c.keys.size(), T("camera keys"), c.duration);
        ImGui::Checkbox(T("Plays at the start"), &c.playOnStart);
        if (ImGui::Button(T("Edit in the Cinematics panel"))) { m_cinematicId = e.ID(); ImGui::SetWindowFocus(WinName("Cinematics").c_str()); }
    });
    ComponentSection<GroundSnapComponent>(e, ICON_ARROW_DOWN, T("Stick to the ground"), [](GroundSnapComponent& c) {
        ImGui::DragFloat(T("Height above ground"), &c.offset, 0.02f, -50.0f, 200.0f, "%.2f m");
        ImGui::Checkbox(T("Tilt with the slope"), &c.align);
    });
    ImGui::PopItemWidth();
}

// --------------------------------------------------------------------- panel ---
void Editor::DrawDetails() {
    ImGui::Begin(WinName("Details").c_str());
    if (autoDetailsScroll >= 0.0f && ImGui::GetScrollMaxY() > 0.0f) ImGui::SetScrollY(std::min(autoDetailsScroll, ImGui::GetScrollMaxY()));
    Entity e = Selected();
    if (!e) {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", T("Click an object in the world (or in the scene list) to see and change everything about it."));
        ImGui::Spacing();
        ImGui::TextWrapped("%s", T("Drag things from the Library to add them. Every object can get behaviours (what it does) and rules (when X happens, do Y)."));
        ImGui::End();
        return;
    }
    auto& tag = e.Get<TagComponent>();
    // header
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s", tag.name.c_str());
    ImGui::Checkbox("##active", &tag.active);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T("Active (unticked objects are hidden and do nothing)"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##name", buf, sizeof(buf))) tag.name = buf;
    ImGui::SetNextItemWidth(-110);
    std::snprintf(buf, sizeof(buf), "%s", tag.tag.c_str());
    if (ImGui::InputTextWithHint("##tag", T("Tag (Player, Enemy, Collectible...)"), buf, sizeof(buf))) tag.tag = buf;
    ImGui::SameLine();
    if (ImGui::BeginCombo("##tags", T("Tags"), ImGuiComboFlags_NoPreview)) {
        for (const char* t : {"Player", "Enemy", "Collectible", "Vehicle", "Mount", "Pedestrian", "Road"})
            if (ImGui::Selectable(t)) tag.tag = t;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", T("tag"));
    if (IconButton(ICON_EXPAND, T("Show it (F)"))) FocusSelected();
    ImGui::SameLine();
    if (IconButton(ICON_CLONE, T("Duplicate (Ctrl+D)"))) DuplicateSelected();
    ImGui::SameLine();
    if (IconButton(ICON_STAR, T("Save to my library"))) SaveToLibrary(e);
    ImGui::SameLine();
    if (IconButton(ICON_TRASH, T("Delete (Del)"))) { DeleteSelected(); ImGui::End(); return; }
    if (m_state == State::Play) ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1), "%s", T("Playing: changes are live and undone when you stop."));

    // transform
    SectionTitle(ICON_ARROWS_UP_DOWN_LEFT_RIGHT, T("Position"));
    auto& t = e.Transform();
    Vec3Control(T("Position"), t.position);
    Vec3Control(T("Rotation"), t.rotation, 0.0f, 0.5f);
    Vec3Control(T("Size"), t.scale, 1.0f);
    bool snapped = e.Has<GroundSnapComponent>();
    if (ImGui::Checkbox(T("Stick to the ground"), &snapped)) {
        if (snapped) e.Add<GroundSnapComponent>(); else e.Remove<GroundSnapComponent>();
        m_scene->SnapToGround();
    }

    DetailsShape(e);
    DetailsBehaviours(e);
    DetailsRules(e);
    DetailsSystems(e);
    DetailsCombat(e);
    DetailsAI(e);
    DetailsChanges(e);
    DetailsComponents(e);

    // add more
    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::Button((std::string(ICON_PLUS "  ") + T("Add more...")).c_str(), {-1, 30})) ImGui::OpenPopup("##addcomp");
    if (ImGui::BeginPopup("##addcomp")) {
        auto item = [&](const char* icon, const char* label, bool has, auto add) {
            if (has) return;
            if (ImGui::MenuItem((std::string(icon) + "  " + T(label)).c_str())) { add(); Snapshot(); }
        };
        ImGui::SeparatorText(T("Gameplay"));
        item(ICON_HEART, "Health", e.Has<HealthComponent>(), [&] { e.Add<HealthComponent>(); });
        item(ICON_BURST, "Breakable", e.Has<DestructibleComponent>(), [&] { e.Add<DestructibleComponent>(); if (!e.Has<BoxColliderComponent>()) e.Add<BoxColliderComponent>(); });
        item(ICON_FIRE_FLAME_CURVED, "Flammable", e.Has<FlammableComponent>(), [&] { e.Add<FlammableComponent>(); });
        item(ICON_ARROWS_UP_DOWN_LEFT_RIGHT, "Physics", e.Has<RigidBodyComponent>(), [&] {
            auto& rb = e.Add<RigidBodyComponent>(); rb.type = BodyType::Dynamic; rb.lockZ = m_camera.mode2D;
            if (!e.Has<BoxColliderComponent>() && !e.Has<SphereColliderComponent>()) e.Add<BoxColliderComponent>();
        });
        item(ICON_VECTOR_SQUARE, "Box collider", e.Has<BoxColliderComponent>(), [&] { e.Add<BoxColliderComponent>(); });
        item(ICON_CIRCLE, "Sphere collider", e.Has<SphereColliderComponent>(), [&] { e.Add<SphereColliderComponent>(); });
        item(ICON_HAND_POINTER, "Touch zone", false, [&] { auto& b = e.GetOrAdd<BoxColliderComponent>(); b.isTrigger = true; });
        ImGui::SeparatorText(T("Systems"));
        item(ICON_HEART_PULSE, "Stats", e.Has<StatsComponent>(), [&] { e.Add<StatsComponent>(); });
        item(ICON_HAND_POINTER, "Interactions", e.Has<InteractableComponent>(), [&] { e.Add<InteractableComponent>(); });
        item(ICON_BOX_OPEN, "Inventory", e.Has<InventoryComponent>(), [&] { e.Add<InventoryComponent>(); });
        item(ICON_STORE, "Shop", e.Has<ShopComponent>(), [&] { e.Add<ShopComponent>(); });
        ImGui::SeparatorText(T("Changes"));
        item(ICON_SEEDLING, "Growth", e.Has<GrowthComponent>(), [&] {
            auto& g = e.Add<GrowthComponent>();
            if (!m_scene->growthDefs.empty()) g.kind = m_scene->growthDefs[0].name;
        });
        item(ICON_WAND_MAGIC_SPARKLES, "Forms", e.Has<FormsComponent>(), [&] { e.Add<FormsComponent>(); });
        ImGui::SeparatorText(T("AI"));
        item(ICON_ROBOT, "Brain (AI)", e.Has<BrainComponent>(), [&] {
            auto& b = e.Add<BrainComponent>();
            BrainState idle;
            idle.name = "Wander";
            idle.action = (int)BrainAction::Wander;
            b.states.push_back(idle);
        });
        ImGui::SeparatorText(T("Combat"));
        item(ICON_USERS, "Team", e.Has<TeamComponent>(), [&] { e.Add<TeamComponent>().team = e.Get<TagComponent>().tag == "Enemy" ? "Enemy" : "Player"; });
        item(ICON_SHIELD_HALVED, "Weaknesses and resistances", e.Has<ResistancesComponent>(), [&] { e.Add<ResistancesComponent>(); });
        item(ICON_BOLT, "Abilities", e.Has<AbilitiesComponent>(), [&] { e.Add<AbilitiesComponent>(); });
        item(ICON_USER_NINJA, "Equipment", e.Has<EquipmentComponent>(), [&] { e.Add<EquipmentComponent>(); });
        item(ICON_RANKING_STAR, "Experience and levels", e.Has<ProgressionComponent>(), [&] {
            auto& p = e.Add<ProgressionComponent>();
            if (e.Get<TagComponent>().tag == "Player") p.perLevel = {{"Health", 10}};
            else { p.xpGives = 20; p.moneyGives = 5; }
        });
        ImGui::SeparatorText(T("Looks"));
        item(ICON_SHAPES, "Editable shape", e.Has<ShapeComponent>(), [&] { auto& s = e.Add<ShapeComponent>(); s.type = "Building"; });
        item(ICON_PALETTE, "Model", e.Has<MeshRendererComponent>(), [&] { e.Add<MeshRendererComponent>(); });
        item(ICON_IMAGE, "Sprite (2D)", e.Has<SpriteRendererComponent>(), [&] { e.Add<SpriteRendererComponent>(); });
        item(ICON_PERSON_RUNNING, "Animation", e.Has<AnimatorComponent>(), [&] { e.Add<AnimatorComponent>(); });
        item(ICON_HAND, "Held / attached", e.Has<AttachComponent>(), [&] { e.Add<AttachComponent>(); });
        item(ICON_FEATHER, "Hair", e.Has<HairComponent>(), [&] { e.Add<HairComponent>(); });
        item(ICON_FLAG, "Cloth", e.Has<ClothComponent>(), [&] { e.Add<ClothComponent>(); });
        item(ICON_WAND_MAGIC_SPARKLES, "Particles", e.Has<ParticleEmitterComponent>(), [&] { e.Add<ParticleEmitterComponent>(); });
        item(ICON_SPRAY_CAN, "Decal", e.Has<DecalComponent>(), [&] { e.Add<DecalComponent>(); });
        item(ICON_LIGHTBULB, "Light", e.Has<PointLightComponent>(), [&] { e.Add<PointLightComponent>(); });
        ImGui::SeparatorText(T("World"));
        item(ICON_MOUNTAIN_SUN, "Terrain", e.Has<TerrainComponent>(), [&] { e.Add<TerrainComponent>(); });
        item(ICON_WATER, "Water", e.Has<WaterComponent>(), [&] { e.Add<WaterComponent>(); });
        item(ICON_ARROW_DOWN, "Stick to the ground", e.Has<GroundSnapComponent>(), [&] { e.Add<GroundSnapComponent>(); });
        item(ICON_CAMERA, "Camera", e.Has<CameraComponent>(), [&] { e.Add<CameraComponent>(); });
        item(ICON_VOLUME_HIGH, "Sound", e.Has<AudioSourceComponent>(), [&] { e.Add<AudioSourceComponent>(); });
        item(ICON_CLAPPERBOARD, "Cinematic", e.Has<CinematicComponent>(), [&] { e.Add<CinematicComponent>(); m_cinematicId = e.ID(); });
        ImGui::EndPopup();
    }
    ImGui::End();
}

} // namespace editor
