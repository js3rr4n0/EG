// Farming (Stardew Valley style), on top of the 3.3 building blocks:
//   FarmField - a patch of ground split in tiles: till it, water it, plant seeds, crops grow one stage per watered day.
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

struct CropInfo { const char* name; int daysPerStage; int sell; int seedPrice; bool regrows; };
const CropInfo kCrops[] = {
    {"Turnip", 1, 35, 20, false},
    {"Potato", 2, 70, 30, false},
    {"Tomato", 2, 45, 50, true},
    {"Corn", 2, 60, 40, true},
    {"Pumpkin", 3, 260, 90, false},
};
const int kCropCount = 5;

int CountItem(Scene& w, const std::string& item) { return (int)std::count(w.game.items.begin(), w.game.items.end(), item); }
bool TakeOne(Scene& w, const std::string& item) {
    auto it = std::find(w.game.items.begin(), w.game.items.end(), item);
    if (it == w.game.items.end()) return false;
    w.game.items.erase(it);
    return true;
}

}   // namespace



class FarmField : public Script {
public:
    struct Tile { int state = 0; int crop = -1, stage = 0, growDays = 0; bool watered = false; Entity soil, plant; };   // state 0 grass, 1 tilled
    std::vector<Tile> tiles;
    int cols = 1, rows = 1, lastDay = -1;
    float size = 1.0f;

    void OnCreate() override {
        cols = std::max(1, PI("columns"));
        rows = std::max(1, PI("rows"));
        size = P("tile");
        tiles.assign(cols * rows, Tile());
        lastDay = World().game.day;
        for (int i = 0; i < (int)tiles.size(); ++i) if (PB("startTilled")) { tiles[i].state = 1; Refresh(i); }
    }
    void OnDestroy() override {
        for (auto& t : tiles) { if (t.soil) World().DestroyEntity(t.soil); if (t.plant) World().DestroyEntity(t.plant); }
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
    // the look of a tile: soil (dry / wet) and the plant at its stage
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
        if (t.crop >= 0) {
            if (!t.plant) {
                t.plant = w.CreateEntity("__crop");
                t.plant.Get<TagComponent>().tag = "__internal";
                t.plant.Add<MeshRendererComponent>();
                t.plant.Transform().position = c + glm::vec3(0, 0.05f, 0);
                t.plant.Transform().rotation.y = (float)((i * 73) % 360);
            }
            t.plant.Get<MeshRendererComponent>().mesh = std::string("Crop ") + kCrops[t.crop].name + " " + std::to_string(t.stage);
        } else if (t.plant) {
            w.DestroyEntity(t.plant);
            t.plant = {};
        }
    }
    void Grow(Scene& w) {
        bool rain = w.environment.weather == 2 || w.environment.weather == 3;
        bool winter = w.SeasonName() == "Winter" && w.calendar.enabled && PB("seasons");
        for (int i = 0; i < (int)tiles.size(); ++i) {
            auto& t = tiles[i];
            if (t.crop >= 0 && (t.watered || rain) && !winter && t.stage < 3) {
                if (++t.growDays >= kCrops[t.crop].daysPerStage) { t.growDays = 0; ++t.stage; }
            }
            t.watered = (rain || PB("sprinklers")) && t.state == 1;
            Refresh(i);
        }
    }
    void OnUpdate(float) override {
        Scene& w = World();
        while (lastDay < w.game.day) { ++lastDay; Grow(w); }
    }
    // what the farmer's tool does here. Returns a short text for the prompt, and acts if `act`.
    std::string Use(int i, const std::string& tool, bool act) {
        Scene& w = World();
        auto& t = tiles[i];
        if (t.crop >= 0 && t.stage == 3) {   // any tool harvests a ripe crop
            if (!act) return std::string("Harvest the ") + kCrops[t.crop].name;
            w.GiveItem(kCrops[t.crop].name);
            w.SpawnEffect("Falling Leaves", Centre(i) + glm::vec3(0, 0.3f, 0), 0.3f);
            Audio::Play("sounds/coin.wav", 0.6f);
            if (kCrops[t.crop].regrows) t.stage = 2, t.growDays = 0; else t.crop = -1, t.stage = 0;
            Refresh(i);
            return "";
        }
        if (tool == "Hoe") {
            if (t.state == 1) return "";
            if (!act) return "Till the soil";
            t.state = 1;
            w.SpawnEffect("Debris Dust", Centre(i), 0.4f);
            Audio::Play("sounds/land.wav", 0.5f);
            Refresh(i);
            return "";
        }
        if (tool == "Watering can") {
            if (t.state != 1 || t.watered) return "";
            if (!act) return "Water";
            t.watered = true;
            w.SpawnEffect("Splash", Centre(i) + glm::vec3(0, 0.2f, 0), 0.4f);
            Refresh(i);
            return "";
        }
        for (int k = 0; k < kCropCount; ++k) {
            if (tool != std::string(kCrops[k].name) + " seeds") continue;
            if (t.state != 1 || t.crop >= 0) return "";
            if (CountItem(w, tool) == 0) return act ? "" : "No seeds left: buy some at the shop";
            if (!act) return std::string("Plant ") + kCrops[k].name;
            TakeOne(w, tool);
            t.crop = k;
            t.stage = 0;
            t.growDays = 0;
            Refresh(i);
            Audio::Play("sounds/coin.wav", 0.25f);
            return "";
        }
        return "";
    }
};
EMBER_BEHAVIOUR(FarmField,
    BehaviourInfo("Farm field", "World",
                  "A field split in tiles. With the Farmer tools: hoe to till, water, plant seeds, harvest. Watered crops grow one "
                  "stage every day (sleep in a bed to start a new day).", "seedling")
        .Int("columns", "Columns", 8, 1, 40)
        .Int("rows", "Rows", 6, 1, 40)
        .Float("tile", "Tile size", 1.0f, 0.5f, 3.0f, "Metres")
        .Bool("startTilled", "Starts tilled", false)
        .Bool("seasons", "Nothing grows in winter", true)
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
        for (int k = 0; k < kCropCount; ++k) {   // the seeds in the bag (items named "<crop> seeds")
            std::string seed = std::string(kCrops[k].name) + " seeds";
            if (CountItem(w, seed) > 0) tools.push_back(seed);
        }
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

