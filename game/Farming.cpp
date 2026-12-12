// Farming (Stardew Valley style), on top of the 3.3 and 3.5 building blocks:
//   FarmField - a patch of ground split in tiles: till it, water it, plant seeds; the crops are objects with Growth.
//   Farmer    - on the player: the tool bar (hoe, watering can, seeds, hands), the tile in front highlighted, click to use.
// Seeds and crops are items (Game data > Items: their prices), a Shop sells and buys them, sleeping is an Interaction
// ("Sleep spot" or "Bed" preset) and the days and seasons are the Calendar (Game data > Calendar).
#include "Common.h"

#include <algorithm>
#include <cmath>
#include <sstream>

using namespace ember;
using namespace ember::game;

namespace {

int CountItem(Scene& w, const std::string& item) { return (int)std::count(w.game.items.begin(), w.game.items.end(), item); }
bool TakeOne(Scene& w, const std::string& item) {
    auto it = std::find(w.game.items.begin(), w.game.items.end(), item);
    if (it == w.game.items.end()) return false;
    w.game.items.erase(it);
    return true;
}

// The five crops of older versions as kinds of growth (Game data > Growth). A farm without any gets these.
void DefaultCrops(Scene& w, bool seasons) {
    struct C { const char* name; float days; bool regrows; };
    const C crops[] = {{"Turnip", 1, false}, {"Potato", 2, false}, {"Tomato", 2, true}, {"Corn", 2, true}, {"Pumpkin", 3, false}};
    for (auto& c : crops) {
        if (w.FindGrowth(c.name)) continue;
        GrowthDef d;
        d.name = c.name;
        d.perStage = c.days;
        d.needsWater = true;
        if (seasons) d.seasons = {"Spring", "Summer", "Fall"};
        d.seed = std::string(c.name) + " seeds";
        d.harvest = c.name;
        d.regrowTo = c.regrows ? 2 : -1;
        for (int k = 0; k < 4; ++k) { GrowthStage st; st.mesh = std::string("Crop ") + c.name + " " + std::to_string(k); d.stages.push_back(st); }
        w.growthDefs.push_back(d);
    }
}

}   // namespace

// The crops are objects with Growth (the engine grows them each day they were watered); the field keeps the tiles
// (grass, tilled, watered) and writes them into its settings, so a saved game keeps the farm as it was.
class FarmField : public Script {
public:
    struct Tile { int state = 0; bool watered = false; std::string kind; Entity soil, plant; };   // state 0 grass, 1 tilled
    std::vector<Tile> tiles;
    int cols = 1, rows = 1, lastDay = -1;
    float size = 1.0f;

    void OnCreate() override {
        Scene& w = World();
        cols = std::max(1, PI("columns"));
        rows = std::max(1, PI("rows"));
        size = P("tile");
        tiles.assign(cols * rows, Tile());
        lastDay = w.game.day;
        bool anySeed = false;
        for (auto& g : w.growthDefs) anySeed |= !g.seed.empty();
        if (!anySeed) DefaultCrops(w, PB("seasons"));
        std::vector<std::pair<int, int>> stages;
        if (!Restore(stages))
            for (int i = 0; i < (int)tiles.size(); ++i) if (PB("startTilled")) tiles[i].state = 1;
        for (int i = 0; i < (int)tiles.size(); ++i) Refresh(i);
        for (auto& [i, st] : stages) if (tiles[i].plant) {   // crops of a saved game
            auto& g = tiles[i].plant.Get<GrowthComponent>();
            g.stage = st >> 8;
            g.progress = (float)(st & 0xff);
            g.watered = tiles[i].watered;
            w.SetGrowthStage(tiles[i].plant, g.stage);
            g.progress = (float)(st & 0xff);
        }
    }
    void OnDestroy() override {
        for (auto& t : tiles) { if (t.soil) World().DestroyEntity(t.soil); if (t.plant) World().DestroyEntity(t.plant); }
    }
    // the tiles as text in the behaviour's settings: "state watered stage progress kind;" per tile
    void Persist() {
        if (!slot) return;
        std::string out;
        for (auto& t : tiles) {
            int stage = 0, progress = 0;
            if (t.plant && t.plant.Has<GrowthComponent>()) { stage = t.plant.Get<GrowthComponent>().stage; progress = (int)t.plant.Get<GrowthComponent>().progress; }
            out += std::to_string(t.state) + " " + (t.watered ? "1" : "0") + " " + std::to_string(stage) + " " + std::to_string(progress) + " " +
                   (t.kind.empty() ? "-" : t.kind) + ";";
        }
        slot->params.text["tiles"] = out;
    }
    bool Restore(std::vector<std::pair<int, int>>& stages) {
        if (!slot || !slot->params.text.count("tiles")) return false;
        std::stringstream all(slot->params.text.at("tiles"));
        std::string one;
        int i = 0;
        while (std::getline(all, one, ';') && i < (int)tiles.size()) {
            std::stringstream ts(one);
            int state = 0, watered = 0, stage = 0, progress = 0;
            std::string kind;
            ts >> state >> watered >> stage >> progress;
            std::getline(ts >> std::ws, kind);
            tiles[i].state = state;
            tiles[i].watered = watered != 0;
            if (kind != "-" && !kind.empty()) { tiles[i].kind = kind; stages.push_back({i, (stage << 8) | std::min(progress, 255)}); }
            ++i;
        }
        return i == (int)tiles.size();
    }
    glm::vec3 Centre(int i) {
        auto& tr = Transform();
        int cx = i % cols, cz = i / cols;
        glm::vec3 local((cx - (cols - 1) * 0.5f) * size, 0.0f, (cz - (rows - 1) * 0.5f) * size);
        float y = glm::radians(tr.rotation.y);
        glm::vec3 r(local.x * std::cos(y) + local.z * std::sin(y), 0.0f, -local.x * std::sin(y) + local.z * std::cos(y));
        return tr.position + r;
    }
    int TileAt(const glm::vec3& p) {
        auto& tr = Transform();
        glm::vec3 d = p - tr.position;
        float y = glm::radians(tr.rotation.y);
        glm::vec3 local(d.x * std::cos(y) - d.z * std::sin(y), 0.0f, d.x * std::sin(y) + d.z * std::cos(y));
        int cx = (int)std::floor(local.x / size + cols * 0.5f), cz = (int)std::floor(local.z / size + rows * 0.5f);
        if (cx < 0 || cz < 0 || cx >= cols || cz >= rows || std::abs(d.y) > 2.0f) return -1;
        return cz * cols + cx;
    }
    // the look of a tile: soil (dry / wet); the crop is an object with Growth
    void Refresh(int i) {
        Scene& w = World();
        auto& t = tiles[i];
        glm::vec3 c = Centre(i);
        if (t.state == 1 && !t.soil) {
            t.soil = w.CreateEntity("__soil");
            t.soil.Get<TagComponent>().tag = "__internal";
            auto& mr = t.soil.Add<MeshRendererComponent>();
            mr.mesh = "Cube";
            mr.roughness = 0.95f;
            mr.castShadows = false;
            t.soil.Transform().position = c + glm::vec3(0, 0.02f, 0);
            t.soil.Transform().rotation.y = Transform().rotation.y;
            t.soil.Transform().scale = glm::vec3(size * 0.94f, 0.06f, size * 0.94f);
        }
        if (t.soil) t.soil.Get<MeshRendererComponent>().color = t.watered ? glm::vec4(0.2f, 0.13f, 0.08f, 1) : glm::vec4(0.5f, 0.34f, 0.2f, 1);
        if (t.plant && !t.plant.Valid()) { t.plant = {}; t.kind.clear(); }   // harvested for good
        if (!t.kind.empty() && !t.plant) {
            t.plant = w.CreateEntity("__crop");
            t.plant.Add<MeshRendererComponent>();
            t.plant.Transform().position = c + glm::vec3(0, 0.05f, 0);
            t.plant.Transform().rotation.y = (float)((i * 73) % 360);
            auto& g = t.plant.Add<GrowthComponent>();
            g.kind = t.kind;
            g.watered = t.watered;
            w.SetGrowthStage(t.plant, 0);
        } else if (t.kind.empty() && t.plant) {
            w.DestroyEntity(t.plant);
            t.plant = {};
        }
        if (t.plant) t.plant.Get<GrowthComponent>().watered = t.watered;
    }
    void NewMorning(Scene& w) {   // the engine grew the crops; the soil dries (or rain and sprinklers water it)
        bool rain = w.environment.weather == 2 || w.environment.weather == 3;
        for (int i = 0; i < (int)tiles.size(); ++i) {
            tiles[i].watered = (rain || PB("sprinklers")) && tiles[i].state == 1;
            Refresh(i);
        }
        Persist();
    }
    void OnUpdate(float) override {
        Scene& w = World();
        if (lastDay < w.game.day) { lastDay = w.game.day; NewMorning(w); }
    }
    // what the farmer's tool does here. Returns a short text for the prompt, and acts if `act`.
    std::string Use(int i, const std::string& tool, bool act) {
        Scene& w = World();
        auto& t = tiles[i];
        if (t.plant && !t.plant.Valid()) { t.plant = {}; t.kind.clear(); }
        if (t.plant && w.IsRipe(t.plant)) {   // any tool harvests a ripe crop
            if (!act) return "Harvest the " + t.kind;
            if (w.Harvest(t.plant, w.Player())) {
                Audio::Play("sounds/coin.wav", 0.6f);
                if (!t.plant.Valid()) { t.plant = {}; t.kind.clear(); }
                Refresh(i);
                Persist();
            }
            return "";
        }
        if (tool == "Hoe") {
            if (t.state == 1) return "";
            if (!act) return "Till the soil";
            t.state = 1;
            w.SpawnEffect("Debris Dust", Centre(i), 0.4f);
            Audio::Play("sounds/land.wav", 0.5f);
            Refresh(i);
            Persist();
            return "";
        }
        if (tool == "Watering can") {
            if (t.state != 1 || t.watered) return "";
            if (!act) return "Water";
            t.watered = true;
            w.SpawnEffect("Splash", Centre(i) + glm::vec3(0, 0.2f, 0), 0.4f);
            Refresh(i);
            Persist();
            return "";
        }
        if (const GrowthDef* d = w.GrowthForSeed(tool)) {
            if (t.state != 1 || !t.kind.empty()) return "";
            if (CountItem(w, tool) == 0) return act ? "" : "No seeds left: buy some at the shop";
            if (!act) return "Plant " + d->name;
            TakeOne(w, tool);
            t.kind = d->name;
            Refresh(i);
            Persist();
            Audio::Play("sounds/coin.wav", 0.25f);
            return "";
        }
        return "";
    }
};
EMBER_BEHAVIOUR(FarmField,
    BehaviourInfo("Farm field", "World",
                  "A field split in tiles. With the Farmer tools: hoe to till, water, plant seeds, harvest. The crops are kinds of "
                  "Growth (Game data > Growth: stages, days, seasons, seed and harvest items); watered ones grow every day (sleep "
                  "to start a new day).", "seedling")
        .Int("columns", "Columns", 8, 1, 40)
        .Int("rows", "Rows", 6, 1, 40)
        .Float("tile", "Tile size", 1.0f, 0.5f, 3.0f, "Metres")
        .Bool("startTilled", "Starts tilled", false)
        .Bool("seasons", "Nothing grows in winter", true, "For the five crops it brings when Game data has none")
        .Bool("sprinklers", "Sprinklers", false, "Every tile is watered each morning"))

class Farmer : public Script {
public:
    std::vector<std::string> tools;
    Entity cursor;
    float useTimer = 0.0f, lastTime = -1.0f;
    bool awake = true;

    void OnCreate() override {
        Scene& w = World();
        cursor = w.CreateEntity("__farm_cursor");
        cursor.Get<TagComponent>().tag = "__internal";
        auto& mr = cursor.Add<MeshRendererComponent>();
        mr.mesh = "Cube";
        mr.color = glm::vec4(1.0f, 0.95f, 0.6f, 1.0f);
        mr.emissive = glm::vec3(0.18f, 0.16f, 0.07f);
        mr.castShadows = false;
        cursor.Transform().scale = glm::vec3(0.0f);
    }
    void OnDestroy() override { if (cursor) World().DestroyEntity(cursor); }

    void Tools(Scene& w) {
        tools = {"Hoe", "Watering can"};
        for (auto& g : w.growthDefs)   // the seeds in the bag (the seed items of Game data > Growth)
            if (!g.seed.empty() && CountItem(w, g.seed) > 0 && std::find(tools.begin(), tools.end(), g.seed) == tools.end()) tools.push_back(g.seed);
        tools.push_back("Hands");
        w.game.toolbar.clear();
        for (auto& t : tools) {
            int n = CountItem(w, t);
            w.game.toolbar.push_back(n > 0 ? t + " x" + std::to_string(n) : t);
        }
        w.game.toolSelected = std::clamp(w.game.toolSelected, 0, (int)tools.size() - 1);
    }

    void OnUpdate(float dt) override {
        Scene& w = World();
        Tools(w);
        if (Blocked(w)) { cursor.Transform().scale = glm::vec3(0.0f); return; }
        for (int k = 0; k < std::min((int)tools.size(), 9); ++k) if (Input::KeyPressed(Key::D1 + k)) w.game.toolSelected = k;
        float wheel = Input::KeyPressed(Key::Tab) ? 1.0f : 0.0f;
        if (wheel > 0.0f) w.game.toolSelected = (w.game.toolSelected + 1) % (int)tools.size();
        std::string tool = tools[w.game.toolSelected];
        // the tile in front of the player
        auto& tr = Transform();
        glm::vec3 fwd = YawForward(tr.rotation.y);
        glm::vec3 at = tr.position + fwd * 0.9f;
        FarmField* field = nullptr;
        int tile = -1;
        for (auto [h, sc] : w.Registry().view<ScriptComponent>().each()) {
            if (!sc.Has("FarmField")) continue;
            Entity fe(h, &w);
            if (auto* f = FindBehaviour<FarmField>(fe, "FarmField")) { int i = f->TileAt(at); if (i >= 0) { field = f; tile = i; break; } }
        }
        if (!field) { cursor.Transform().scale = glm::vec3(0.0f); return; }
        glm::vec3 c = field->Centre(tile);
        cursor.Transform().position = c + glm::vec3(0, 0.07f, 0);
        cursor.Transform().rotation.y = field->Transform().rotation.y;
        cursor.Transform().scale = glm::vec3(field->size * 0.98f, 0.015f, field->size * 0.98f);
        std::string what = field->Use(tile, tool, false);
        if (!what.empty()) w.hudPrompt = "Click   " + what;
        useTimer -= dt;
        if ((Input::MousePressed(Mouse::Left) || Input::KeyPressed(Key::F)) && useTimer <= 0.0f && !what.empty()) {
            useTimer = 0.25f;
            PlayAnim(entity, {"Strike", "Attack1"}, 1.6f, false);
            field->Use(tile, tool, true);
        }
    }
};
EMBER_BEHAVIOUR(Farmer,
    BehaviourInfo("Farmer", "Characters",
                  "Farming tools for the player: 1-9 or Tab pick a tool (hoe, watering can, seeds, hands), click (or F) uses it on the "
                  "highlighted tile of a Farm field. Sell crops and buy seeds at a Shop, sleep in a Bed to start a new day.", "person-digging"))

