// Saving and loading a game in progress (Scene::SaveGame / LoadGame): the level as it is now - every object with its
// components (positions, health, stats, inventories, levels, growth...), the time and the weather - plus the progress:
// score, items, flags, quests, the day. Files go to saves/<slot>.json next to the game.
#include "ember/Core.h"
#include "ember/Scene.h"
#include "ember/GameText.h"
#include "ember/Serializer.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace ember {

using json = nlohmann::json;

std::string Scene::SavePath(const std::string& slot) {
    std::string s;
    for (char c : slot.empty() ? std::string("slot1") : slot) s += (std::isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '_';
    return "saves/" + s + ".json";
}

bool Scene::HasSave(const std::string& slot) const { return std::filesystem::exists(SavePath(slot)); }

bool Scene::SaveGame(const std::string& slot) {
    // characters in another form are saved as their normal selves, then change back
    std::vector<std::pair<entt::entity, int>> formed;
    for (auto [h, f] : m_registry.view<FormsComponent>().each())
        if (f.current >= 0) formed.push_back({h, f.current});
    for (auto& [h, form] : formed) ChangeFormImpl({h, this}, -1, true);
    json root;
    json scene = json::parse(SceneSerializer::ToString(*this), nullptr, false);
    for (auto& [h, form] : formed) ChangeFormImpl({h, this}, form, true);
    if (scene.is_discarded()) return false;
    // leave out what behaviours make while the game runs (soil, crops of farm fields, shots, cursors): they make it again
    if (scene.contains("entities")) {
        json kept = json::array();
        for (auto& e : scene["entities"]) {
            std::string name = e.value("name", ""), tag = e.value("tag", "");
            if (name.rfind("__", 0) == 0 || tag.rfind("__", 0) == 0) continue;
            kept.push_back(e);
        }
        scene["entities"] = kept;
    }
    root["scene"] = scene;
    json g;
    g["score"] = game.score;
    g["lives"] = game.lives;
    g["items"] = game.items;
    g["hasCheckpoint"] = game.hasCheckpoint;
    g["checkpoint"] = {game.checkpoint.x, game.checkpoint.y, game.checkpoint.z};
    g["time"] = game.time;
    g["collectiblesTotal"] = game.collectiblesTotal;
    g["collectiblesTaken"] = game.collectiblesTaken;
    g["day"] = game.day;
    g["trackedQuest"] = game.trackedQuest;
    json flags = json::object();
    for (auto& [k, v] : game.flags) flags[k] = v;
    g["flags"] = flags;
    json quests = json::object();
    for (auto& [k, q] : game.questState) quests[k] = {q.state, q.step};
    g["quests"] = quests;
    root["game"] = g;
    root["level"] = name;
    std::error_code ec;
    std::filesystem::create_directories("saves", ec);
    std::ofstream out(SavePath(slot));
    if (!out) { ShowMessage("Could not save the game", 2.0f); return false; }
    out << root.dump();
    ShowMessage("Game saved", 1.5f);
    return true;
}

// ---------------------------------------------------------------- 4.0: going to another level ---
// The player's progress goes along: items, money, flags, quests, the day, and the hero's health, stats, level and gear.
std::string Scene::TravelState() {
    json g;
    g["score"] = game.score;
    g["lives"] = game.lives;
    g["items"] = game.items;
    g["day"] = game.day;
    g["timeOfDay"] = environment.timeOfDay;
    g["trackedQuest"] = game.trackedQuest;
    json flags = json::object();
    for (auto& [k, v] : game.flags) flags[k] = v;
    g["flags"] = flags;
    json quests = json::object();
    for (auto& [k, q] : game.questState) quests[k] = {q.state, q.step};
    g["quests"] = quests;
    if (Entity p = Player()) {
        json pj;
        if (auto* h = p.TryGet<HealthComponent>()) { pj["hp"] = h->hp; pj["maxHp"] = h->maxHp - h->equipBonus; }
        if (auto* st = p.TryGet<StatsComponent>()) {
            json s = json::object();
            for (auto& v : st->stats) s[v.name] = {v.value, v.max - v.bonus};
            pj["stats"] = s;
        }
        if (auto* eq = p.TryGet<EquipmentComponent>()) pj["equipment"] = eq->slots;
        if (auto* pr = p.TryGet<ProgressionComponent>()) { pj["level"] = pr->level; pj["xp"] = pr->xp; }
        g["player"] = pj;
    }
    return g.dump();
}

void Scene::ApplyTravel(const std::string& state) {
    json g = json::parse(state, nullptr, false);
    if (!g.is_object()) return;
    game.score = g.value("score", game.score);
    game.lives = g.value("lives", game.lives);
    game.items = g.value("items", game.items);
    game.day = g.value("day", game.day);
    if (environment.dayNight && g.contains("timeOfDay")) environment.timeOfDay = g["timeOfDay"];
    game.trackedQuest = g.value("trackedQuest", game.trackedQuest);
    json flags = g.value("flags", json::object()), quests = g.value("quests", json::object());
    for (auto& [k, v] : flags.items()) game.flags[k] = v.get<int>();
    for (auto& [k, v] : quests.items())
        if (v.is_array() && v.size() >= 2) { GameState::QuestProgress q; q.state = v[0]; q.step = v[1]; game.questState[k] = q; }
    Entity p = Player();
    if (!p || !g.contains("player")) return;
    auto& pj = g["player"];
    if (pj.contains("equipment")) {
        auto& eq = p.GetOrAdd<EquipmentComponent>();
        eq.slots = pj["equipment"].get<std::map<std::string, std::string>>();
        UpdateRPG(0.0f);   // the gear's bonuses on before health is set
    }
    if (auto* pr = p.TryGet<ProgressionComponent>()) { pr->level = pj.value("level", pr->level); pr->xp = pj.value("xp", pr->xp); }
    if (auto* h = p.TryGet<HealthComponent>(); h && pj.contains("hp")) {
        h->maxHp = pj.value("maxHp", h->maxHp - h->equipBonus) + h->equipBonus;
        h->hp = std::min((float)pj["hp"], h->maxHp);
    }
    if (auto* st = p.TryGet<StatsComponent>(); st && pj.contains("stats"))
        for (auto& v : st->stats)
            if (pj["stats"].contains(v.name)) {
                auto& s = pj["stats"][v.name];
                v.max = (float)s[1] + v.bonus;
                v.value = std::min((float)s[0], v.max);
            }
}

bool Scene::PlacePlayerAt(const std::string& objectName) {
    Entity p = Player(), at = FindByName(objectName);
    if (!p || !at) return false;
    auto& tf = p.Transform();
    tf.position = at.Transform().position + glm::vec3(0.0f, 0.1f, 0.0f);
    tf.rotation.y = at.Transform().rotation.y;
    if (auto* rb = p.TryGet<RigidBodyComponent>()) rb->velocity = glm::vec3(0.0f);
    game.checkpoint = tf.position + glm::vec3(0.0f, 0.2f, 0.0f);
    game.hasCheckpoint = true;
    return true;
}

bool Scene::LoadGame(const std::string& slot) {
    if (!HasSave(slot)) { ShowMessage("There is no saved game", 1.5f); return false; }
    m_pendingLoad = slot.empty() ? "slot1" : slot;
    return true;
}

void Scene::ApplyLoad() {
    std::string slot = m_pendingLoad;
    m_pendingLoad.clear();
    std::ifstream in(SavePath(slot));
    std::stringstream ss;
    ss << in.rdbuf();
    json root = json::parse(ss.str(), nullptr, false);
    if (root.is_discarded() || !root.contains("scene")) { ShowMessage("The saved game is damaged", 2.0f); return; }
    bool god = game.godMode;
    Stop();
    if (!SceneSerializer::FromString(*this, root["scene"].dump())) return;
    m_restoring = true;
    Start();
    m_restoring = false;
    game.godMode = god;
    auto& g = root["game"];
    game.score = g.value("score", 0);
    game.lives = g.value("lives", 0);
    game.items = g.value("items", std::vector<std::string>{});
    game.hasCheckpoint = g.value("hasCheckpoint", false);
    if (g.contains("checkpoint") && g["checkpoint"].size() == 3) game.checkpoint = {g["checkpoint"][0], g["checkpoint"][1], g["checkpoint"][2]};
    game.time = g.value("time", 0.0f);
    game.collectiblesTotal = g.value("collectiblesTotal", game.collectiblesTotal);
    game.collectiblesTaken = g.value("collectiblesTaken", 0);
    game.day = g.value("day", 1);
    game.trackedQuest = g.value("trackedQuest", std::string());
    game.flags.clear();
    json flags = g.value("flags", json::object()), quests = g.value("quests", json::object());   // kept alive while iterating
    for (auto& [k, v] : flags.items()) game.flags[k] = v.get<int>();
    game.questState.clear();
    for (auto& [k, v] : quests.items())
        if (v.is_array() && v.size() >= 2) { GameState::QuestProgress q; q.state = v[0]; q.step = v[1]; game.questState[k] = q; }
    if (calendar.enabled) game.season = SeasonName();
    ShowMessage("Game loaded", 1.5f);
}

}   // namespace ember
