#include "ember/ui/GameHud.h"
#include <filesystem>
// Headless engine tests (no window / GPU needed): physics, triggers, scripts, serialization.
#include <ember/Ember.h>
#include "../game/Lua.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <filesystem>

using namespace ember;

static int g_failed = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++g_failed; std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); } \
                              else { std::printf("ok:   " __VA_ARGS__); std::printf("\n"); } } while (0)

static Entity Ground(Scene& s) {
    Entity g = s.CreateEntity("Ground");
    g.Transform().position = {0, -0.5f, 0};
    g.Transform().scale = {20, 1, 20};
    g.Add<RigidBodyComponent>().type = BodyType::Static;
    g.Add<BoxColliderComponent>();
    return g;
}

int main() {
    // 1. A dynamic box falls and comes to rest on the ground.
    {
        Scene s;
        Ground(s);
        Entity box = s.CreateEntity("Box");
        box.Transform().position = {0, 5, 0};
        box.Add<RigidBodyComponent>();
        box.Add<BoxColliderComponent>();
        s.Start();
        for (int i = 0; i < 180; ++i) s.Update(1.0f / 60.0f);
        float y = box.Transform().position.y;
        CHECK(std::abs(y - 0.5f) < 0.05f, "box rests on ground (y=%.3f)", y);
        CHECK(box.Get<RigidBodyComponent>().grounded, "box is grounded");
    }
    // 2. A bouncy sphere bounces back up.
    {
        Scene s;
        Ground(s);
        Entity ball = s.CreateEntity("Ball");
        ball.Transform().position = {0, 4, 0};
        auto& rb = ball.Add<RigidBodyComponent>();
        rb.restitution = 0.8f;
        ball.Add<SphereColliderComponent>();
        s.Start();
        float maxUp = 0.0f;
        for (int i = 0; i < 120; ++i) { s.Update(1.0f / 60.0f); maxUp = std::max(maxUp, ball.Get<RigidBodyComponent>().velocity.y); }
        CHECK(maxUp > 5.0f, "sphere bounces (max upward velocity %.2f)", maxUp);
    }
    // 3. Player walking into a coin triggers the Coin script, which destroys it.
    {
        Scene s;
        Ground(s);
        Entity player = s.CreateEntity("Player");
        player.Get<TagComponent>().tag = "Player";
        player.Transform().position = {-3, 0.5f, 0};
        player.Add<RigidBodyComponent>();
        player.Add<BoxColliderComponent>();
        Entity coin = s.CreateEntity("Coin");
        coin.Transform().position = {0, 0.8f, 0};
        coin.Add<SphereColliderComponent>().isTrigger = true;
        coin.Add<ScriptComponent>().Add("Coin");
        s.Start();
        for (int i = 0; i < 120; ++i) {
            player.Get<RigidBodyComponent>().velocity.x = 4.0f;
            s.Update(1.0f / 60.0f);
        }
        CHECK(!s.FindByName("Coin"), "coin collected and destroyed by its script");
        s.Stop();
    }
    // 4. Scene round-trips through JSON.
    {
        Scene a;
        Ground(a);
        Entity e = a.CreateEntity("Thing");
        e.Transform().position = {1, 2, 3};
        e.Add<MeshRendererComponent>().color = {0.1f, 0.2f, 0.3f, 1.0f};
        e.Add<ScriptComponent>().Add("Spinner");
        std::string json = SceneSerializer::ToString(a);
        Scene b;
        bool ok = SceneSerializer::FromString(b, json);
        Entity t = b.FindByName("Thing");
        CHECK(ok && t && t.Transform().position == glm::vec3(1, 2, 3) && t.Get<MeshRendererComponent>().color.g == 0.2f &&
              t.Get<ScriptComponent>().Has("Spinner") && t.ID() == e.ID(), "scene serializes and loads back");
        CHECK(SceneSerializer::ToString(b) == json, "serialization is stable");
    }
    // 5. Demo scenes load.
    for (auto* path : {"scenes/demo3d.scene.json", "scenes/demo2d.scene.json", "scenes/empty.scene.json", "scenes/lost_sanctuary.scene.json"}) {
        Scene s;
        CHECK(SceneSerializer::Load(s, path) && s.EntityCount() > 0, "loads %s", path);
    }
    // 6. Lots of entities stay cheap.
    {
        Scene s;
        Ground(s);
        for (int i = 0; i < 300; ++i) {
            Entity e = s.CreateEntity("Crate");
            e.Transform().position = {(float)(i % 15) - 7.0f, 1.0f + (float)(i / 15) * 1.1f, 0};
            e.Add<RigidBodyComponent>();
            e.Add<BoxColliderComponent>();
        }
        s.Start();
        for (int i = 0; i < 60; ++i) s.Update(1.0f / 60.0f);
        CHECK(ProcessMemoryMB() < 100.0, "300 physics bodies, process memory %.1f MB", ProcessMemoryMB());
    }
    // 7. Procedural terrain: deterministic height, flattened courtyard, characters stand on it.
    {
        TerrainComponent t;
        t.flatRadius = 20.0f;
        float a = TerrainSystem::Height(t, 120.0f, -40.0f), b = TerrainSystem::Height(t, 120.0f, -40.0f);
        CHECK(a == b && std::abs(TerrainSystem::Height(t, 0, 0)) < 0.3f, "terrain height is deterministic and flattened (%.2f)", a);
        Scene s;
        CHECK(SceneSerializer::Load(s, "scenes/lost_sanctuary.scene.json"), "loads the Lost Sanctuary demo");
        s.Start();
        for (int i = 0; i < 180; ++i) s.Update(1.0f / 60.0f);
        Entity p = s.FindByName("Player");
        float ground = 0.0f;
        s.TerrainHeight(p.Transform().position.x, p.Transform().position.z, ground);
        CHECK(p && p.Get<RigidBodyComponent>().grounded && std::abs(p.Transform().position.y - ground) < 0.35f,
              "player stands on the terrain (y=%.2f ground=%.2f)", p.Transform().position.y, ground);
        // walk the player into the stairs: step-up must lift it
        Entity box = s.CreateEntity("Step");
        box.Transform().position = p.Transform().position + glm::vec3(0, 0.15f, -1.0f);
        box.Transform().scale = {2, 0.3f, 1};
        box.Add<BoxColliderComponent>();
        float y0 = p.Transform().position.y;
        float maxY = y0;
        for (int i = 0; i < 40; ++i) { p.Transform().position.z -= 2.0f / 60.0f; s.Update(1.0f / 60.0f); maxY = std::max(maxY, p.Transform().position.y); }
        CHECK(maxY > y0 + 0.25f, "characters climb steps (rose %.2f m)", maxY - y0);
        s.Stop();
    }
    // 11. A tilted box tumbles and settles flat on the ground (oriented-box collisions).
    {
        Scene s;
        Ground(s);
        Entity box = s.CreateEntity("Tilted");
        box.Transform().position = {0, 3, 0};
        box.Transform().rotation = {30, 20, 25};
        box.Add<RigidBodyComponent>().freezeRotation = false;
        box.Add<BoxColliderComponent>();
        s.Start();
        for (int i = 0; i < 360; ++i) s.Update(1.0f / 60.0f);
        float y = box.Transform().position.y;
        CHECK(y > 0.4f && y < 0.75f, "tilted box settles on the ground (y=%.3f)", y);
        s.Stop();
    }
    // 12. Buoyant crate floats, heavy one sinks.
    {
        Scene s;
        Entity w = s.CreateEntity("Water");
        w.Transform().position = {0, 0, 0};
        w.Transform().scale = {20, 1, 20};
        w.Add<WaterComponent>();
        Entity bottom = s.CreateEntity("Bottom");
        bottom.Transform().position = {0, -6, 0};
        bottom.Transform().scale = {20, 1, 20};
        bottom.Add<RigidBodyComponent>().type = BodyType::Static;
        bottom.Add<BoxColliderComponent>();
        Entity light = s.CreateEntity("Light");
        light.Transform().position = {-2, 2, 0};
        light.Add<RigidBodyComponent>().buoyancy = 1.6f;
        light.Add<BoxColliderComponent>();
        Entity heavy = s.CreateEntity("Heavy");
        heavy.Transform().position = {2, 2, 0};
        heavy.Add<RigidBodyComponent>().buoyancy = 0.4f;
        heavy.Add<BoxColliderComponent>();
        s.Start();
        for (int i = 0; i < 600; ++i) s.Update(1.0f / 60.0f);
        float yl = light.Transform().position.y, yh = heavy.Transform().position.y;
        CHECK(std::abs(yl) < 0.6f, "buoyant crate floats at the surface (y=%.2f)", yl);
        CHECK(yh < -4.5f, "heavy crate sinks (y=%.2f)", yh);
        s.Stop();
    }
    // 13. Destruction replaces a wall with debris pieces.
    {
        Scene s;
        Ground(s);
        Entity wall = s.CreateEntity("Wall");
        wall.Transform().position = {0, 1.5f, 0};
        wall.Transform().scale = {3, 3, 0.6f};
        wall.Add<BoxColliderComponent>();
        wall.Add<DestructibleComponent>().pieces = 3;
        s.Start();
        size_t before = 0; s.Each([&](Entity) { ++before; });
        s.Break(wall, {0, 1.5f, 1}, 6.0f);
        for (int i = 0; i < 120; ++i) s.Update(1.0f / 60.0f);
        size_t after = 0, debris = 0;
        s.Each([&](Entity e) { ++after; if (e.Has<RigidBodyComponent>() && e.Get<RigidBodyComponent>().type == BodyType::Dynamic) ++debris; });
        CHECK(!s.FindByName("Wall") && debris >= 9, "wall breaks into %zu debris pieces", debris);
        bool fine = true;
        s.Each([&](Entity e) {   // chips may fly off this small test floor; check those still over it
            glm::vec3 p = e.Transform().position;
            if (e.Has<RigidBodyComponent>() && e.Get<RigidBodyComponent>().type == BodyType::Dynamic && std::abs(p.x) < 9.0f && std::abs(p.z) < 9.0f && p.y < -0.2f) fine = false;
        });
        CHECK(fine, "debris stays above the ground");
        s.Stop();
    }
    // 14. Shapes: a character walks up parametric stairs and stands on a building's roof collision.
    {
        Scene s;
        Ground(s);
        Entity st = s.CreateEntity("Stairs");
        auto& sc = st.Add<ShapeComponent>();
        sc.type = "Stairs";
        sc.params.num["height"] = 2.5f; sc.params.num["length"] = 4.5f; sc.params.num["steps"] = 10.0f;
        Entity p = s.CreateEntity("Walker");
        p.Transform().position = {0, 0.1f, 3.3f};
        auto& rb = p.Add<RigidBodyComponent>();
        rb.type = BodyType::Dynamic; rb.friction = 0; rb.stepHeight = 0.45f; rb.freezeRotation = true;
        auto& bc = p.Add<BoxColliderComponent>(); bc.halfExtents = {0.25f, 0.9f, 0.25f}; bc.offset = {0, 0.9f, 0};
        s.Start();
        float maxY = 0.0f;
        for (int i = 0; i < 240; ++i) {   // walk toward -Z (up the stairs)
            rb.velocity.x = 0; rb.velocity.z = -2.0f;
            s.Update(1.0f / 60.0f);
            maxY = std::max(maxY, p.Transform().position.y);
        }
        CHECK(maxY > 2.2f, "walks up shape stairs (reached %.2f m of 2.5)", maxY);
        std::string key = st.Get<MeshRendererComponent>().mesh;
        CHECK(key.rfind("shape:Stairs", 0) == 0 && key.find("height=2.5") != std::string::npos && key.find("steps") == std::string::npos, "shape model key (%s)", key.c_str());
        Scene::RayHit hit;
        CHECK(s.Raycast({0, 5, 0}, {0, -1, 0}, 10.0f, hit) && hit.entity == st, "raycast hits the stairs");
        s.Stop();
    }
    // 15. Sculpting changes the terrain height and survives save / load.
    {
        Scene s;
        Entity t = s.CreateEntity("Terrain");
        auto& tc = t.Add<TerrainComponent>();
        tc.heightScale = 0.0f;
        float before = TerrainSystem::Height(tc, 10, 10);
        for (int i = 0; i < 10; ++i) s.SculptTerrain({10, 10}, 6.0f, 1.0f, 0);
        float raised = TerrainSystem::Height(t.Get<TerrainComponent>(), 10, 10);
        CHECK(raised > before + 5.0f, "raise brush lifts the ground (%.2f -> %.2f)", before, raised);
        for (int i = 0; i < 30; ++i) s.SculptTerrain({10, 10}, 8.0f, 1.0f, 2, 3.0f);
        float flat = TerrainSystem::Height(t.Get<TerrainComponent>(), 10, 10);
        CHECK(std::abs(flat - 3.0f) < 0.5f, "flatten brush levels to 3 m (%.2f)", flat);
        std::string json = SceneSerializer::ToString(s);
        Scene b;
        SceneSerializer::FromString(b, json);
        Entity t2 = b.FindByName("Terrain");
        float loaded = t2 ? TerrainSystem::Height(t2.Get<TerrainComponent>(), 10, 10) : -99.0f;
        CHECK(std::abs(loaded - flat) < 0.02f, "sculpted terrain saved and loaded (%.2f vs %.2f)", loaded, flat);
    }
    // 16. Classes are scene data: custom ones replace the built-in five.
    {
        Scene s;
        CHECK(s.Classes().size() == 5 && s.Classes()[1].name == "Warrior", "built-in classes");
        Scene::CharacterClass k; k.name = "Paladin"; k.hp = 220; k.healSpell = true;
        s.classes.push_back(k);
        Scene b;
        SceneSerializer::FromString(b, SceneSerializer::ToString(s));
        CHECK(b.Classes().size() == 1 && b.Classes()[0].name == "Paladin" && b.Classes()[0].hp == 220.0f, "custom classes saved and loaded");
    }
    // 17. Story: conversations with answers, quests and flags survive saving and drive the game.
    {
        Scene s;
        Quest q; q.id = "cat"; q.title = "Find the cat"; q.steps = {"Look around", "Bring it home"}; q.rewardScore = 50;
        s.quests.push_back(q);
        Dialogue d; d.id = "hello"; d.speakerName = "Ana";
        DialogueLine l0; l0.text = "Help me?";
        DialogueChoice yes; yes.text = "Sure"; yes.next = 1; yes.actions = {{StoryActionType::StartQuest, "cat", 1}, {StoryActionType::SetFlag, "kind", 1}};
        DialogueChoice secret; secret.text = "Secret"; secret.next = -1; secret.condition = {StoryConditionType::HasItem, "Key", 0};
        l0.choices = {yes, secret};
        DialogueLine l1; l1.text = "Thanks!"; l1.next = -1;
        d.lines = {l0, l1};
        d.when = {StoryConditionType::QuestNotStarted, "cat", 0};
        s.dialogues.push_back(d);
        s.menus.titleScreen = true; s.menus.title = "Cats"; s.menus.titleButtons.push_back({"Level 2", 4, "levels/two.scene.json"});
        Scene b;
        SceneSerializer::FromString(b, SceneSerializer::ToString(s));
        const Dialogue* bd = b.FindDialogue("hello");
        CHECK(bd && bd->lines.size() == 2 && bd->lines[0].choices.size() == 2 && bd->lines[0].choices[1].condition.type == StoryConditionType::HasItem &&
              bd->when.type == StoryConditionType::QuestNotStarted, "conversation saved and loaded");
        CHECK(b.FindQuest("cat") && b.FindQuest("cat")->steps.size() == 2, "quest saved and loaded");
        CHECK(b.menus.titleScreen && b.menus.title == "Cats" && b.menus.titleButtons.size() == 4 && b.menus.titleButtons[3].action == 4,
              "menus saved and loaded");
        b.Start();
        CHECK(b.StartConversation("hello"), "conversation starts");
        CHECK(b.Talk().choices.size() == 1, "answers with unmet conditions are hidden (%zu shown)", b.Talk().choices.size());
        b.PickChoice(0);
        CHECK(b.QuestStatus("cat") == 1 && b.Flag("kind") == 1 && b.Talk().text == "Thanks!", "an answer starts the quest and sets the flag");
        b.ContinueTalk();
        CHECK(!b.InDialog(), "conversation ends");
        b.AdvanceQuest("cat");
        CHECK(b.QuestStatus("cat") == 1 && b.QuestStep("cat") == 1, "quest moves to its second step");
        b.AdvanceQuest("cat");
        CHECK(b.QuestStatus("cat") == 2 && b.game.score == 50, "last step completes the quest and pays the reward");
        CHECK(!b.Check(b.FindDialogue("hello")->when), "a finished quest blocks its intro conversation");
    }
    {   // 18. 3.2: stacked items, art style saved, modeler models built and saved, cut-away material
        Scene s;
        s.GiveItem("Turnip seeds");
        s.GiveItem("Turnip seeds");
        s.TakeItem("Turnip seeds");
        CHECK(s.game.items.size() == 1 && s.HasItem("Turnip seeds"), "items stack (seeds x2, one used)");
        s.environment.style = 6;
        s.environment.styleOutline = 2.5f;
        Scene b;
        SceneSerializer::FromString(b, SceneSerializer::ToString(s));
        CHECK(b.environment.style == 6 && std::abs(b.environment.styleOutline - 2.5f) < 1e-4f, "art style saved and loaded");
        CHECK(ArtStyleNames().size() == 19 && std::string(ArtStyleNames()[5]) == "Cel shading", "19 art styles");
        ModelDesc d;
        ModelPart box;
        box.shape = ModelShape::Box;
        box.bevel = 0.2f;
        d.parts.push_back(box);
        ModelPart ring;
        ring.shape = ModelShape::Torus;
        ring.position = {0, 1, 0};
        ring.color = {1, 0, 0};
        d.parts.push_back(ring);
        auto built = BuildModel(d);
        CHECK(built.parts.size() == 2 && built.merged.indices.size() / 3 == built.triPart.size(), "two shapes join into one model (%zu parts)",
              built.parts.size());
        float nearest = 9.0f;   // how close the box gets to its sharp corner
        for (auto& v : built.merged.vertices) if (v.position.y < 0.6f) nearest = std::min(nearest, glm::length(v.position - glm::vec3(0.5f)));
        CHECK(nearest > 0.05f, "rounded box: corners rounded off (%.3f from the sharp corner)", nearest);
        float before = 0.0f;
        for (auto& v : built.merged.vertices) before = std::max(before, v.position.z);
        d.sculpt.push_back({{0.0f, 0.0f, 0.5f}, 0.3f, 0.2f, 0});
        auto sculpted = BuildModel(d);
        float after = 0.0f;
        for (auto& v : sculpted.merged.vertices) after = std::max(after, v.position.z);
        CHECK(after > before + 0.1f, "sculpt brush pulls the surface out (%.2f -> %.2f)", before, after);
        d.paint.push_back({{0.0f, 1.0f, 0.5f}, 0.2f, {0, 0, 1}});
        auto painted = BuildModel(d);
        CHECK(painted.parts.size() == 3, "painting adds a colour (%zu materials)", painted.parts.size());
        std::string mp = "test_model.model.json";
        SaveModelDesc(mp, d);
        ModelDesc l;
        bool ok = LoadModelDesc(mp, l);
        std::remove(mp.c_str());
        CHECK(ok && l.parts.size() == 2 && l.parts[0].bevel == 0.2f && l.sculpt.size() == 1 && l.paint.size() == 1 && l.parts[1].shape == ModelShape::Torus,
              "model saved and loaded");
        Material m1, m2;
        m2.cutAbove = 0.4f;
        CHECK(!(m1 == m2), "cut-away walls draw in their own batch");
    }
    {   // 19. 3.3 systems: stats, items, shops, interactions, calendar
        Scene s;
        Entity p = s.CreateEntity("Hero");
        p.Get<TagComponent>().tag = "Player";
        auto& st = p.Add<StatsComponent>();
        st.stats.push_back({"Hunger", 50.0f, 0.0f, 100.0f, -10.0f});
        st.stats.push_back({"Energy", 20.0f, 0.0f, 100.0f, 0.0f});
        p.Add<RulesComponent>().rules.push_back([] { Rule r; r.trigger = RuleTrigger::StatEmpty; r.arg = "Hunger";
            RuleStep a; a.action = RuleAction::SetFlag; a.text = "starving"; a.value = 1; r.steps.push_back(a); return r; }());
        ItemDef apple;
        apple.name = "Apple"; apple.price = 5; apple.usable = true; apple.stats = {{"Hunger", 30.0f}};
        s.itemDefs.push_back(apple);
        ItemDef seeds;
        seeds.name = "Seeds"; seeds.price = 20;
        s.itemDefs.push_back(seeds);
        Entity fridge = s.CreateEntity("Fridge");
        fridge.Transform().position = {1, 0, 0};
        InteractionDef eat;
        eat.name = "Eat"; eat.duration = 1.0f; eat.cost = 4; eat.stats = {{"Hunger", 40.0f}};
        RuleStep done; done.action = RuleAction::SetFlag; done.text = "ate"; done.value = 1; eat.effects.push_back(done);
        fridge.Add<InteractableComponent>().actions.push_back(eat);
        Entity shop = s.CreateEntity("Shop");
        shop.Add<ShopComponent>().sells = {"Seeds"};
        s.calendar.enabled = true;
        s.calendar.daysPerSeason = 2;
        s.environment.dayNight = true;
        s.environment.timeOfDay = 22.0f;
        s.Start();
        s.game.score = 30;
        for (int i = 0; i < 60; ++i) s.Update(1.0f / 60.0f);
        CHECK(std::abs(s.GetStat(p, "Hunger") - 40.0f) < 0.5f, "stats change every second (%.1f)", s.GetStat(p, "Hunger"));
        CHECK(s.GetStat(p, "Money") == 30.0f && s.HasStat(p, "Money"), "the player's money is the score");
        s.GiveItem("Apple");
        CHECK(s.UseItem(p, "Apple") && s.CountItem("Apple") == 0 && s.GetStat(p, "Hunger") > 65.0f, "using an item changes stats and uses it up");
        CHECK(s.StartInteraction(p, fridge, 0) && s.Doing(p) && s.game.score == 26, "an interaction starts and costs money");
        float h0 = s.GetStat(p, "Hunger");
        for (int i = 0; i < 70; ++i) s.Update(1.0f / 60.0f);
        CHECK(!s.Doing(p) && s.Flag("ate") == 1 && s.GetStat(p, "Hunger") >= std::min(96.0f, h0 + 25.0f), "it fills the stat over its time, then its actions run (%d %d %.1f %.1f)", (int)(s.Doing(p) != nullptr), s.Flag("ate"), h0, s.GetStat(p, "Hunger"));
        s.OpenShop(shop);
        CHECK(s.game.choice.open && s.game.choice.options.size() == 1, "the shop lists what it sells");
        s.game.choice.onPick(0);
        CHECK(s.CountItem("Seeds") == 1 && s.game.score == 6, "buying takes money and gives the item");
        s.CloseChoiceMenu();
        s.SetStat(p, "Hunger", 0.5f);
        for (int i = 0; i < 10; ++i) s.Update(1.0f / 60.0f);
        CHECK(s.Flag("starving") == 1, "a stat running out fires the rule");
        int day = s.game.day;
        s.SleepUntil(6.0f);
        CHECK(s.game.day == day + 1 && std::abs(s.environment.timeOfDay - 6.0f) < 0.01f && s.GetStat(p, "Energy") == 100.0f,
              "sleeping until morning: next day, energy back");
        s.SkipTime(48.0f);
        CHECK(s.game.day == day + 3 && s.SeasonName() == "Summer" && s.DayOfSeason() == 2, "the calendar runs through the seasons (%s %d)",
              s.SeasonName().c_str(), s.DayOfSeason());
        Scene b;
        SceneSerializer::FromString(b, SceneSerializer::ToString(s));
        Entity bf = b.FindByName("Fridge"), bp = b.FindByName("Hero");
        CHECK(b.itemDefs.size() == 2 && b.itemDefs[0].stats.size() == 1 && b.calendar.enabled && b.calendar.daysPerSeason == 2,
              "items and calendar saved and loaded");
        CHECK(bf && bf.TryGet<InteractableComponent>() && bf.Get<InteractableComponent>().actions[0].effects.size() == 1 &&
              bp.TryGet<StatsComponent>() && bp.Get<StatsComponent>().stats.size() == 2 && b.FindByName("Shop").TryGet<ShopComponent>(),
              "stats, interactions and shops saved and loaded");
    }
    {   // 20. 3.4 combat: teams, resistances, abilities, projectiles, experience and levels
        Scene s;
        TeamDef tp; tp.name = "Player";
        TeamDef te; te.name = "Enemy";
        TeamDef tv; tv.name = "Villager"; tv.peaceful = true;
        s.combat.teams = {tp, te, tv};
        auto body = [&](const char* name, glm::vec3 pos, float hp) {
            Entity e = s.CreateEntity(name);
            e.Transform().position = pos;
            e.Add<BoxColliderComponent>();
            auto& h = e.Add<HealthComponent>();
            h.hp = h.maxHp = hp; h.invulnerableTime = 0.0f; h.ragdoll = false;
            return e;
        };
        Entity p = body("Hero", {0, 0, 0}, 100);
        p.Get<TagComponent>().tag = "Player";
        Entity ally = body("Ally", {-1.2f, 0, -1.2f}, 50);
        ally.Add<TeamComponent>().team = "Player";
        Entity foe = body("Slime", {0.0f, 0, -1.6f}, 100);
        foe.Get<TagComponent>().tag = "Enemy";
        foe.Add<ResistancesComponent>().list = {{"Fire", 2.0f}, {"Ice", 0.5f}};
        auto& fp = foe.Add<ProgressionComponent>();
        fp.xpGives = 60; fp.moneyGives = 7;
        Entity villager = body("Villager", {1.2f, 0, -1.2f}, 30);
        villager.Add<TeamComponent>().team = "Villager";
        auto& ab = p.Add<AbilitiesComponent>();
        AbilityDef slash; slash.name = "Slash"; slash.kind = (int)AbilityKind::Melee; slash.damage = 20; slash.range = 2.2f; slash.knockback = 0;
        AbilityDef fire; fire.name = "Fireball"; fire.kind = (int)AbilityKind::Projectile; fire.damage = 10; fire.damageType = "Fire";
        fire.speed = 20; fire.range = 20; fire.costStat = "Mana"; fire.cost = 10; fire.cooldown = 0.2f;
        AbilityDef heal; heal.name = "Heal"; heal.kind = (int)AbilityKind::Self; heal.selfStats = {{"Health", 30}};
        AbilityDef nova; nova.name = "Nova"; nova.kind = (int)AbilityKind::Area; nova.radius = 3; nova.damage = 5; nova.minLevel = 2;
        ab.list = {slash, fire, heal, nova};
        p.Add<StatsComponent>().stats.push_back({"Mana", 15.0f, 0.0f, 30.0f, 0.0f});
        auto& pp = p.Add<ProgressionComponent>();
        pp.xpFirst = 50; pp.perLevel = {{"Health", 10}};
        p.Add<RulesComponent>().rules.push_back([] { Rule r; r.trigger = RuleTrigger::LevelUp; r.arg = "4";
            RuleStep a; a.action = RuleAction::SetFlag; a.text = "level4"; a.value = 1; r.steps.push_back(a); return r; }());
        s.Start();
        CHECK(s.Hostile(p, foe) && !s.Hostile(p, ally) && !s.Hostile(p, villager) && !s.Hostile(foe, villager) && s.TeamOf(foe) == "Enemy",
              "teams: foes, friends and peaceful ones");
        CHECK(s.UseAbility(p, 0, foe), "a melee ability is used");
        CHECK(foe.Get<HealthComponent>().hp == 80.0f && ally.Get<HealthComponent>().hp == 50.0f && villager.Get<HealthComponent>().hp == 30.0f,
              "melee hits the foe in front, not friends or peaceful ones (%.0f %.0f %.0f)", foe.Get<HealthComponent>().hp,
              ally.Get<HealthComponent>().hp, villager.Get<HealthComponent>().hp);
        CHECK(!s.UseAbility(p, 0, foe) && s.AbilityCooldown(p, 0) > 0.0f, "cooldown");
        CHECK(!s.CanUseAbility(p, 3), "abilities unlock at a level");
        CHECK(s.UseAbility(p, 1, foe) && std::abs(s.GetStat(p, "Mana") - 5.0f) < 0.01f, "a projectile costs mana");
        for (int i = 0; i < 30; ++i) s.Update(1.0f / 60.0f);
        bool weakShown = false;
        for (auto& pop : s.game.popups) weakShown |= pop.text == "Weak!";
        CHECK(foe.Get<HealthComponent>().hp == 60.0f && weakShown, "the projectile flies and hits; fire does double to a weak foe (%.0f)",
              foe.Get<HealthComponent>().hp);
        std::string why;
        CHECK(!s.CanUseAbility(p, 1, &why) && why == "Not enough Mana", "not enough mana (%s)", why.c_str());
        s.Hurt(foe, 10.0f, "Ice", p);
        CHECK(foe.Get<HealthComponent>().hp == 55.0f, "ice is resisted (half)");
        s.Hurt(ally, 10.0f, "Fire", p);
        CHECK(ally.Get<HealthComponent>().hp == 50.0f, "no friendly fire");
        int score0 = s.game.score;
        s.Hurt(foe, 1000.0f, "Physical", p);
        CHECK(s.LevelOf(p) == 2 && pp.xp == 10 && s.game.score == score0 + 7 && p.Get<HealthComponent>().maxHp == 110.0f,
              "beating a foe gives experience and money; a level raises health (lv %d xp %d)", s.LevelOf(p), pp.xp);
        CHECK(s.CanUseAbility(p, 3), "the level unlocks the ability");
        p.Get<HealthComponent>().hp = 50.0f;
        CHECK(s.UseAbility(p, 2) && p.Get<HealthComponent>().hp == 80.0f, "a self ability heals");
        s.GiveXP(p, 500);
        CHECK(s.LevelOf(p) >= 4 && s.Flag("level4") == 1, "experience rules: level %d", s.LevelOf(p));
        Scene b;
        SceneSerializer::FromString(b, SceneSerializer::ToString(s));
        Entity bp = b.FindByName("Hero");
        CHECK(b.combat.teams.size() == 3 && b.combat.teams[2].peaceful && bp && bp.TryGet<AbilitiesComponent>() &&
              bp.Get<AbilitiesComponent>().list.size() == 4 && bp.Get<AbilitiesComponent>().list[1].costStat == "Mana" &&
              bp.TryGet<ProgressionComponent>() && bp.Get<ProgressionComponent>().level == s.LevelOf(p) &&
              b.FindByName("Ally").TryGet<TeamComponent>(), "teams, abilities and levels saved and loaded");
    }
    {   // 21. 3.5 brains: states and rules, fighting, fleeing, needs, paths
        Scene s;
        auto body = [&](const char* name, glm::vec3 pos, float hp) {
            Entity e = s.CreateEntity(name);
            e.Transform().position = pos;
            e.Add<BoxColliderComponent>();
            auto& h = e.Add<HealthComponent>();
            h.hp = h.maxHp = hp; h.invulnerableTime = 0.0f; h.ragdoll = false; h.destroyOnDeath = false;
            return e;
        };
        Entity ground = s.CreateEntity("Ground");
        ground.Transform().position = {0, -0.5f, 0};
        ground.Transform().scale = {60, 1, 60};
        ground.Add<BoxColliderComponent>();
        Entity hero = body("Hero", {0, 0.5f, 6}, 500);
        hero.Get<TagComponent>().tag = "Player";
        Entity guard = body("Guard", {0, 0.5f, 0}, 100);
        guard.Get<TagComponent>().tag = "Enemy";
        AbilityDef slash; slash.name = "Slash"; slash.kind = (int)AbilityKind::Melee; slash.damage = 10; slash.range = 1.8f; slash.cooldown = 0.3f;
        guard.Add<AbilitiesComponent>().list.push_back(slash);
        auto& br = guard.Add<BrainComponent>();
        br.sight = 12.0f;
        BrainState wander; wander.name = "Wander"; wander.action = (int)BrainAction::Wander; wander.radius = 2.0f;
        wander.next.push_back({(int)BrainCondition::SeesFoe, "", 0, 1});
        BrainState fight; fight.name = "Fight"; fight.action = (int)BrainAction::Fight; fight.speed = 4.0f;
        fight.next.push_back({(int)BrainCondition::HealthBelow, "", 30, 2});
        fight.next.push_back({(int)BrainCondition::NoFoe, "", 1.0f, 0});
        BrainState flee; flee.name = "Flee"; flee.action = (int)BrainAction::Flee; flee.speed = 5.0f;
        RuleStep shout; shout.action = RuleAction::SetFlag; shout.text = "guard_fled"; shout.value = 1; flee.onEnter.push_back(shout);
        br.states = {wander, fight, flee};
        // a sim with needs and a fridge, behind a wall
        Entity sim = body("Sim", {-10, 0.5f, 0}, 100);
        sim.Add<StatsComponent>().stats.push_back({"Hunger", 10.0f, 0.0f, 100.0f, 0.0f});
        BrainState needs; needs.name = "Live"; needs.action = (int)BrainAction::Needs; needs.speed = 3.0f;
        sim.Add<BrainComponent>().states = {needs};
        Entity wall = s.CreateEntity("Wall");
        wall.Transform().position = {-10, 1, -3};
        wall.Transform().scale = {6, 2, 0.4f};
        wall.Add<BoxColliderComponent>();
        Entity fridge = s.CreateEntity("Fridge");
        fridge.Transform().position = {-10, 0.5f, -6};
        InteractionDef eat; eat.name = "Eat"; eat.duration = 1.0f; eat.stats = {{"Hunger", 60.0f}};
        fridge.Add<InteractableComponent>().actions.push_back(eat);
        s.Start();
        std::vector<glm::vec3> path;
        CHECK(s.FindPath(sim, {-10, 0.5f, -6}, path) && path.size() >= 2, "a path goes around the wall (%d points)", (int)path.size());
        float hero0 = hero.Get<HealthComponent>().hp;
        for (int i = 0; i < 240; ++i) s.Update(1.0f / 60.0f);
        CHECK(s.BrainStateName(guard) == "Fight" && hero.Get<HealthComponent>().hp < hero0, "the guard sees the player, goes to fight and hits (%s, %.0f)",
              s.BrainStateName(guard).c_str(), hero.Get<HealthComponent>().hp);
        guard.Get<HealthComponent>().hp = 20.0f;
        float d0 = glm::distance(guard.Transform().position, hero.Transform().position);
        for (int i = 0; i < 90; ++i) s.Update(1.0f / 60.0f);
        CHECK(s.BrainStateName(guard) == "Flee" && s.Flag("guard_fled") == 1 &&
              glm::distance(guard.Transform().position, hero.Transform().position) > d0 + 2.0f, "low health: it flees (and its actions run)");
        for (int i = 0; i < 600 && s.GetStat(sim, "Hunger") < 50.0f; ++i) s.Update(1.0f / 60.0f);
        CHECK(s.GetStat(sim, "Hunger") >= 50.0f, "a brain with needs walks around the wall to the fridge and eats (%.0f)", s.GetStat(sim, "Hunger"));
        s.SetBrainState(guard, "Wander");
        CHECK(s.BrainStateName(guard) == "Wander", "a rule can change the state");
        Scene b;
        SceneSerializer::FromString(b, SceneSerializer::ToString(s));
        Entity bg = b.FindByName("Guard");
        CHECK(bg && bg.TryGet<BrainComponent>() && bg.Get<BrainComponent>().states.size() == 3 && bg.Get<BrainComponent>().states[1].next.size() == 2 &&
              bg.Get<BrainComponent>().states[2].onEnter.size() == 1, "brains saved and loaded");
    }
    {   // 22. 3.5 growth stages, forms, saving and loading, HUD text
        Scene s;
        GrowthDef wheat; wheat.name = "Wheat"; wheat.perStage = 1; wheat.needsWater = true; wheat.harvest = "Wheat"; wheat.harvestCount = 2; wheat.regrowTo = 1;
        for (int k = 0; k < 3; ++k) { GrowthStage st; st.scale = 0.4f + 0.3f * k; wheat.stages.push_back(st); }
        GrowthDef egg; egg.name = "Egg"; egg.byTime = true; egg.perStage = 0.5f;
        for (int k = 0; k < 2; ++k) { GrowthStage st; st.mesh = k ? "Capsule" : "Sphere"; egg.stages.push_back(st); }
        s.growthDefs = {wheat, egg};
        Entity p = s.CreateEntity("Hero");
        p.Get<TagComponent>().tag = "Player";
        auto& hp = p.Add<HealthComponent>(); hp.hp = hp.maxHp = 100; hp.ragdoll = false;
        p.Add<StatsComponent>().stats.push_back({"Mana", 50.0f, 0.0f, 100.0f, 0.0f});
        auto& fc = p.Add<FormsComponent>();
        FormDef wolf; wolf.name = "Wolf"; wolf.key = ""; wolf.scale = 1.5f; wolf.speed = 1.6f; wolf.duration = 1.0f; wolf.cooldown = 0.0f;
        wolf.costStat = "Mana"; wolf.cost = 20; wolf.replaceAbilities = true;
        AbilityDef bite; bite.name = "Bite"; wolf.abilities = {bite};
        fc.forms.push_back(wolf);
        AbilityDef punch; punch.name = "Punch";
        p.Add<AbilitiesComponent>().list.push_back(punch);
        Entity plant = s.CreateEntity("Wheat 1");
        plant.Transform().scale = glm::vec3(2.0f);
        plant.Add<MeshRendererComponent>();
        plant.Add<GrowthComponent>().kind = "Wheat";
        Entity e = s.CreateEntity("Egg 1");
        e.Add<MeshRendererComponent>();
        e.Add<GrowthComponent>().kind = "Egg";
        s.Start();
        s.Update(1.0f / 60.0f);
        CHECK(std::abs(plant.Transform().scale.x - 0.8f) < 0.01f, "the first stage's size (%.2f)", plant.Transform().scale.x);
        s.GrowAll(1.0f);
        CHECK(plant.Get<GrowthComponent>().stage == 0, "dry: it does not grow");
        s.Water(plant);
        s.GrowAll(1.0f);
        s.Water(plant);
        s.GrowAll(1.0f);
        CHECK(s.IsRipe(plant) && std::abs(plant.Transform().scale.x - 2.0f) < 0.01f, "watered days: ripe at the last stage");
        CHECK(s.Harvest(plant, p) && s.CountItem(p, "Wheat") == 2 && plant.Get<GrowthComponent>().stage == 1, "harvest: 2 wheat, grows back to stage 2");
        for (int i = 0; i < 40; ++i) s.Update(1.0f / 60.0f);
        CHECK(e.Get<GrowthComponent>().stage == 1 && e.Get<MeshRendererComponent>().mesh == "Capsule", "growth by time changes the model");
        CHECK(s.ChangeForm(p, 0) && s.FormOf(p) == 0 && std::abs(p.Transform().scale.x - 1.5f) < 0.01f && std::abs(s.GetStat(p, "Mana") - 30.0f) < 0.01f &&
              p.Get<AbilitiesComponent>().list[0].name == "Bite" && std::abs(s.SpeedMultiplier(p) - 1.6f) < 0.01f, "a form: size, cost, abilities, speed");
        s.game.score = 77;
        s.game.flags["met_king"] = 1;
        s.SetFlag("met_king", 1);
        std::filesystem::remove_all("saves");
        CHECK(s.SaveGame("test") && s.HasSave("test"), "saved");
        CHECK(s.FormOf(p) == 0, "still in its form after saving");
        for (int i = 0; i < 90; ++i) s.Update(1.0f / 60.0f);
        CHECK(s.FormOf(p) == -1 && std::abs(p.Transform().scale.x - 1.0f) < 0.01f && p.Get<AbilitiesComponent>().list[0].name == "Punch", "the form runs out");
        s.game.score = 1;
        s.Harvest(plant, p);
        s.DestroyEntity(e);
        CHECK(s.LoadGame("test"), "loading");
        s.Update(1.0f / 60.0f);
        Entity lp = s.Player();
        Entity lplant = s.FindByName("Wheat 1");
        CHECK(s.game.score == 77 && s.Flag("met_king") == 1 && lp && s.CountItem(lp, "Wheat") == 2 && s.FindByName("Egg 1") &&
              lplant && lplant.Get<GrowthComponent>().stage == 1 && std::abs(s.GetStat(lp, "Mana") - 30.0f) < 0.01f &&
              std::abs(lp.Transform().scale.x - 1.0f) < 0.01f, "the loaded game is the saved one (score %d)", s.game.score);
        s.hud.elements.push_back({});
        CHECK(ui::FillHudText(s, "Gold {score}, mana {stat:Mana}/{max:Mana}, wheat {item:Wheat}") == "Gold 77, mana 30/100, wheat 2",
              "HUD text: %s", ui::FillHudText(s, "Gold {score}, mana {stat:Mana}/{max:Mana}, wheat {item:Wheat}").c_str());
        std::filesystem::remove_all("saves");
    }
    {   // 23. 3.6 the game's language: engine texts, the game's own texts, saving them
        Scene s;
        s.translations["es"]["Magic sword"] = "Espada mágica";
        s.UseLanguage("en");
        CHECK(std::string(GT("Game saved")) == "Game saved" && GT(std::string("Magic sword")) == "Magic sword", "English: as written");
        s.UseLanguage("es");
        CHECK(std::string(GT("Game saved")) == "Partida guardada" && GT(std::string("Magic sword")) == "Espada mágica" &&
              std::string(GT("Unknown words")) == "Unknown words", "Spanish: engine texts, the game's texts, the rest as written");
        s.gameLanguage = "es";
        ItemDef d; d.name = "Magic sword"; d.description = "Cuts anything"; s.itemDefs.push_back(d);
        auto texts = s.PlayerTexts();
        CHECK(std::find(texts.begin(), texts.end(), "Cuts anything") != texts.end(), "the game's texts are found for translating");
        std::string json = SceneSerializer::ToString(s);
        Scene b;
        CHECK(SceneSerializer::FromString(b, json) && b.gameLanguage == "es" && b.translations["es"]["Magic sword"] == "Espada mágica", "language and translations are saved");
        s.UseLanguage("en");
        ForgetGameTexts(nullptr);
    }
    {   // 24. 3.7 per-object style, screen effects, fonts
        Scene s;
        Entity e = s.CreateEntity("Toon hero");
        auto& mr = e.Add<MeshRendererComponent>();
        mr.shading = 1; mr.toonBands = 4; mr.rim = 0.5f; mr.rimColor = {1, 0.5f, 0}; mr.outline = 3.0f; mr.outlineColor = {0.1f, 0.1f, 0.2f};
        s.environment.styleLayers.push_back({11, 0.7f});
        s.environment.lut = "luts/vivid.png"; s.environment.lutAmount = 0.5f;
        s.environment.postShader = "effects/scanlines.glsl"; s.environment.postParams = {0.1f, 0.2f, 0.3f, 0.4f};
        s.hud.font = "fonts/Fredoka.ttf"; s.hud.titleFont = "fonts/Bangers.ttf";
        Scene b;
        CHECK(SceneSerializer::FromString(b, SceneSerializer::ToString(s)), "loads back");
        Entity be = b.FindByName("Toon hero");
        auto& bm = be.Get<MeshRendererComponent>();
        CHECK(bm.shading == 1 && bm.toonBands == 4 && std::abs(bm.rim - 0.5f) < 1e-4f && bm.outline == 3.0f && bm.outlineColor.z > 0.19f,
              "the object's style is saved");
        CHECK(b.environment.styleLayers.size() == 1 && b.environment.styleLayers[0].style == 11 && b.environment.lut == "luts/vivid.png" &&
              std::abs(b.environment.lutAmount - 0.5f) < 1e-4f && b.environment.postShader == "effects/scanlines.glsl" &&
              std::abs(b.environment.postParams.w - 0.4f) < 1e-4f, "style layers, colour table and shader are saved");
        CHECK(b.hud.font == "fonts/Fredoka.ttf" && b.hud.titleFont == "fonts/Bangers.ttf", "fonts are saved");
    }
    {   // 25. 3.8 equipment, status effects, crafting
        Scene s;
        ItemDef sword; sword.name = "Iron sword"; sword.slot = "Weapon"; sword.damage = 5; sword.bonuses = {{"Mana", 20}, {"Health", 30}};
        AbilityDef slash; slash.name = "Slash"; sword.abilities = {slash};
        ItemDef ring; ring.name = "Fire ring"; ring.slot = "Ring"; ring.armor = 3; ring.speed = 0.2f; ring.status = "Burning";
        ItemDef herb; herb.name = "Herb";
        ItemDef potion; potion.name = "Potion"; potion.usable = true; potion.stats = {{"Health", 20}};
        s.itemDefs = {sword, ring, herb, potion};
        RecipeDef r; r.result = "Potion"; r.needs = {{"Herb", 2}}; s.recipes = {r};
        Entity p = s.CreateEntity("Hero");
        p.Get<TagComponent>().tag = "Player";
        auto& hp = p.Add<HealthComponent>(); hp.hp = hp.maxHp = 100; hp.ragdoll = false; hp.invulnerableTime = 0.0f;
        p.Add<StatsComponent>().stats.push_back({"Mana", 50.0f, 0.0f, 100.0f, 0.0f});
        s.Start();
        s.game.items = {"Iron sword", "Fire ring", "Herb", "Herb", "Herb"};
        CHECK(s.Equip(p, "Iron sword") && s.Equip(p, "Fire ring"), "wears a sword and a ring");
        CHECK(s.CountItem("Iron sword") == 0 && s.EquippedIn(p, "Weapon") == "Iron sword", "the sword left the bag for the hand");
        CHECK(std::abs(s.StatMax(p, "Mana") - 120.0f) < 0.01f && std::abs(p.Get<HealthComponent>().maxHp - 130.0f) < 0.01f, "bonuses raise the most");
        CHECK(p.Has<AbilitiesComponent>() && p.Get<AbilitiesComponent>().list.size() == 1, "the sword gives its slash");
        CHECK(s.EquipDamage(p) == 5.0f && s.EquipArmor(p) == 3.0f && std::abs(s.SpeedMultiplier(p) - 1.2f) < 0.01f, "damage, armour and speed");
        std::string saved = SceneSerializer::ToString(s);
        CHECK(!s.ApplyStatus(p, "Burning"), "the fire ring protects from burning");
        CHECK(s.ApplyStatus(p, "Poison") && s.HasStatus(p, "Poison"), "poisoned");
        float before = p.Get<HealthComponent>().hp;
        for (int i = 0; i < 70; ++i) s.Update(1.0f / 30.0f);
        CHECK(p.Get<HealthComponent>().hp < before - 3.0f, "poison hurts each second (%.1f -> %.1f)", before, p.Get<HealthComponent>().hp);
        CHECK(s.ApplyStatus(p, "Stun") && s.Stunned(p) && s.SpeedMultiplier(p) == 0.0f && !s.CanUseAbility(p, 0), "stunned: no moving, no abilities");
        s.RemoveStatus(p, "");
        CHECK(!s.HasStatus(p, ""), "cured");
        CHECK(s.Unequip(p, "Weapon") && s.CountItem("Iron sword") == 1 && std::abs(s.StatMax(p, "Mana") - 100.0f) < 0.01f &&
              p.Get<AbilitiesComponent>().list.empty(), "taking it off gives everything back");
        CHECK(s.Craft(p, 0) && s.CountItem("Potion") == 1 && s.CountItem("Herb") == 1 && !s.Craft(p, 0), "crafting uses the herbs once");
        // a saved game: bonuses are saved without the items and come back once
        Scene b;
        CHECK(SceneSerializer::FromString(b, saved), "loads back");
        b.Start();
        b.Update(1.0f / 30.0f);
        Entity bp = b.FindByName("Hero");
        CHECK(std::abs(b.StatMax(bp, "Mana") - 120.0f) < 0.01f && bp.Get<AbilitiesComponent>().list.size() == 1 && b.EquippedIn(bp, "Ring") == "Fire ring",
              "worn items come back once (max %.0f, %d abilities)", b.StatMax(bp, "Mana"), (int)bp.Get<AbilitiesComponent>().list.size());
    }
    {   // 26. 4.0 Lua scripts: start/update, the ember table, errors, endless loops
        std::filesystem::create_directories(AssetPath("scripts"));
        std::string path = AssetPath("scripts") + "/_test.lua";
        {
            std::ofstream f(path);
            f << "local t = 0\n"
                 "function start() ember.give('Gem', 2); ember.set_flag('started', 7) end\n"
                 "function update(dt) t = t + dt; ember.move(1 * dt, 0, 0); if t > 0.5 then ember.change_stat('Mana', -1) end end\n"
                 "function interact(user, action) ember.add_score(5) end\n";
        }
        Scene s;
        Entity p = s.CreateEntity("Hero");
        p.Get<TagComponent>().tag = "Player";
        p.Add<StatsComponent>().stats.push_back({"Mana", 50.0f, 0.0f, 100.0f, 0.0f});
        Entity box = s.CreateEntity("Scripted");
        auto& slot = box.Add<ScriptComponent>().Add("LuaScript");
        slot.params.text["file"] = "scripts/_test.lua";
        slot.params.text["prompt"] = "Poke";
        s.Start();
        for (int i = 0; i < 40; ++i) s.Update(1.0f / 40.0f);
        CHECK(s.CountItem("Gem") == 2 && s.Flag("started") == 7, "start() ran: items and flags");
        CHECK(box.Transform().position.x > 0.8f && box.Transform().position.x < 1.2f, "update(dt) moved it (x = %.2f)", box.Transform().position.x);
        CHECK(s.GetStat(p, "Mana") < 50.0f, "stats from Lua");
        CHECK(box.Has<InteractableComponent>() && s.StartInteraction(p, box, 0) && s.game.score == 5, "interact() when the player uses it");
        CHECK(game::LuaError("scripts/_test.lua").empty(), "no errors");
        {
            std::ofstream f(path);
            f << "function update(dt) while true do end end\n";
        }
        Scene b;
        Entity bb = b.CreateEntity("Loop");
        bb.Add<ScriptComponent>().Add("LuaScript").params.text["file"] = "scripts/_test.lua";
        b.Start();
        b.Update(1.0f / 30.0f);
        CHECK(game::LuaError("scripts/_test.lua").find("too long") != std::string::npos, "an endless loop stops with an error");
        std::filesystem::remove(path);
    }
    {   // 26b. Lua feel: shake, hit-stop and slow motion end by themselves, more health, abilities on demand
        std::string path = AssetPath("scripts") + "/_feel.lua";
        {
            std::ofstream f(path);
            f << "function start()\n"
                 "  ember.shake(0.4); ember.hitstop(0.1, 0.05)\n"
                 "  local boss = ember.find('Boss'); ember.set_max_health(boss, 1500)\n"
                 "  ember.set_flag('fan', ember.ability(boss, 'Fox fire', ember.player(), -20) and 1 or 0)\n"
                 "end\n"
                 "function update(dt) if ember.pressed('T') then ember.time_scale(0.3, 0.2) end end\n";
        }
        Scene s;
        Entity p = s.CreateEntity("Hero");
        p.Get<TagComponent>().tag = "Player";
        p.Transform().position = {0, 0, 8};
        p.Add<HealthComponent>();
        Entity boss = s.CreateEntity("Boss");
        boss.Add<HealthComponent>();
        AbilityDef fire;
        fire.name = "Fox fire";
        fire.kind = (int)AbilityKind::Projectile;
        fire.cooldown = 5.0f;
        boss.Add<AbilitiesComponent>().list.push_back(fire);
        Entity d = s.CreateEntity("Director");
        d.Add<ScriptComponent>().Add("LuaScript").params.text["file"] = "scripts/_feel.lua";
        s.Start();
        s.Update(1.0f / 60.0f);
        CHECK(s.cameraShake > 0.0f && s.timeHold > 0.0f && std::abs(s.timeHoldScale - 0.05f) < 1e-4f, "shake and hit-stop from Lua");
        for (int i = 0; i < 10; ++i) s.Update(1.0f / 60.0f);
        CHECK(s.timeHold == 0.0f && s.timeScale == 1.0f, "the hit-stop ends by itself after 0.1 real seconds");
        CHECK(boss.Get<HealthComponent>().maxHp == 1500.0f && boss.Get<HealthComponent>().hp == 1500.0f, "set_max_health raises and fills it");
        CHECK(s.Flag("fan") == 1, "ability() used the boss's ability on demand");
        s.HoldTime(0.2f, 0.3f);
        s.paused = true;
        for (int i = 0; i < 30; ++i) s.Update(1.0f / 60.0f);
        bool held = s.timeHold > 0.0f;
        s.paused = false;
        for (int i = 0; i < 20; ++i) s.Update(1.0f / 60.0f);
        CHECK(held && s.timeHold == 0.0f, "slow motion waits during a pause and still ends after it");
        CHECK(game::LuaError("scripts/_feel.lua").empty(), "no Lua errors %s", game::LuaError("scripts/_feel.lua").c_str());
        std::filesystem::remove(path);
    }
    {   // 27. 4.0 baked level navigation: two floors joined by stairs
        Scene s;
        auto solid = [&](const char* n, glm::vec3 pos, glm::vec3 size) {
            Entity e = s.CreateEntity(n);
            e.Transform().position = pos;
            e.Transform().scale = size;
            e.Add<RigidBodyComponent>().type = BodyType::Static;
            e.Add<BoxColliderComponent>();
            return e;
        };
        solid("Ground", {0, -0.5f, 0}, {40, 1, 40});
        solid("Upstairs", {10, 2.75f, 2.5f}, {10, 0.5f, 15});   // x 5..15, z -5..10, top at 3
        for (int i = 0; i < 10; ++i) {   // the only way up: steps at z 7..9
            float top = 0.3f * (i + 1);
            solid("Step", {0.25f + 0.5f * i, top * 0.5f, 8}, {0.5f, top, 2});
        }
        s.navigation.bake = true;
        s.Start();
        const LevelNav* ln = s.LevelNavigation();
        CHECK(ln && ln->layers >= 2, "the level is mapped with two floors (%d)", ln ? ln->layers : 0);
        std::vector<glm::vec3> path;
        bool ok = ln && ln->FindPath({-5, 0, -8}, {10, 3, 0}, path);
        bool climbed = false;
        for (auto& q : path) climbed |= q.z > 6.0f;
        CHECK(ok && !path.empty() && std::abs(path.back().y - 3.0f) < 0.2f && climbed, "a way upstairs goes over the steps (%d points)", (int)path.size());
        ok = ln && ln->FindPath({-5, 0, -8}, {10, 0, 0}, path);
        float top = 0.0f;
        for (auto& q : path) top = std::max(top, q.y);
        CHECK(ok && top < 0.2f, "a way to the ground under the upper floor stays downstairs");
        Entity w = s.CreateEntity("Walker");
        w.Transform().position = {-5, 0, -8};
        CHECK(s.FindPath(w, {10, 3, 0}, path) && std::abs(path.back().y - 3.0f) < 0.2f, "characters use the map to reach another floor");
    }
    {   // 28. 4.0 animation names and hits that land later
        Model m;
        m.clips.resize(3);
        m.clips[0].name = "Armature|Idle_Loop"; m.clips[1].name = "mixamo.com|Jog_Fwd"; m.clips[2].name = "Armature|Swing";
        std::vector<std::pair<std::string, std::string>> names = {{"Run", "mixamo.com|Jog_Fwd"}, {"Attack", "Armature|Swing"}};
        CHECK(m.FindClip("Run", names) == 1 && m.FindClip("attack", names) == 2 && m.FindClip("Idle", names) == 0 && m.FindClip("Jump", names) < 0,
              "clip names: Run and Attack play this model's own clips");
        Scene s;
        auto body = [&](const char* name, glm::vec3 pos) {
            Entity e = s.CreateEntity(name);
            e.Transform().position = pos;
            e.Add<BoxColliderComponent>();
            auto& h = e.Add<HealthComponent>();
            h.hp = h.maxHp = 100; h.invulnerableTime = 0.0f; h.ragdoll = false;
            return e;
        };
        Entity p = body("Hero", {0, 0, 0});
        p.Get<TagComponent>().tag = "Player";
        Entity foe = body("Foe", {0, 0, -1.5f});
        foe.Get<TagComponent>().tag = "Enemy";
        AbilityDef punch; punch.name = "Punch"; punch.kind = (int)AbilityKind::Melee; punch.damage = 10; punch.knockback = 0; punch.hitDelay = 0.3f;
        p.Add<AbilitiesComponent>().list = {punch};
        s.Start();
        CHECK(s.UseAbility(p, 0, foe) && foe.Get<HealthComponent>().hp == 100.0f, "a punch with a delay does not land at once");
        for (int i = 0; i < 12; ++i) s.Update(1.0f / 60.0f);
        float early = foe.Get<HealthComponent>().hp;
        for (int i = 0; i < 12; ++i) s.Update(1.0f / 60.0f);
        CHECK(early == 100.0f && foe.Get<HealthComponent>().hp == 90.0f, "it lands 0.3 s later (%.0f, then %.0f)", early, foe.Get<HealthComponent>().hp);
        for (int i = 0; i < 40; ++i) s.Update(1.0f / 60.0f);
        s.ApplyStatus(p, "Stun");
        bool used = s.UseAbility(p, 0, foe);
        for (int i = 0; i < 30; ++i) s.Update(1.0f / 60.0f);
        CHECK(!used || foe.Get<HealthComponent>().hp == 90.0f, "a stunned attacker's late hit is cancelled");
    }
    {   // 29. 4.0 the sample game: its levels load, dig spots give memory stones, the lever opens the gate, levels pass on progress
        std::string game = std::string(EMBER_ASSET_DIR) + "/../samples/The Lake That Remembers";
        if (std::filesystem::exists(game + "/project.json")) {
            SetProjectRoot(game);
            Scene s;
            bool loaded = SceneSerializer::Load(s, AssetPath("levels/lake.scene.json"));
            CHECK(loaded && s.Player() && s.FindByName("Maren") && s.FindDialogue("maren_intro") && s.itemDefs.size() >= 10,
                  "the lake level loads (hero, Maren, conversations, items)");
            s.Start();
            for (int i = 0; i < 10; ++i) s.Update(1.0f / 30.0f);
            Entity p = s.Player();
            CHECK(s.QuestStatus("lake") == 1 && s.EquippedIn(p, "Weapon") == "Shovel" && p.Get<AbilitiesComponent>().list.size() == 3,
                  "the quest starts and the shovel is in hand with its swings");
            bool held = false;
            for (auto [h, at] : s.Registry().view<AttachComponent>().each()) held |= at.fromItem == "Shovel";
            CHECK(held, "the shovel hangs from the hero's hand");
            Entity spot = s.FindByName("Soft earth by the old house");
            p.Transform().position = spot.Transform().position + glm::vec3(0, 0.3f, 1.4f);
            bool started = s.StartInteraction(p, spot, 0);
            for (int i = 0; i < 90; ++i) s.Update(1.0f / 30.0f);
            CHECK(started && s.CountItem("Memory stone") == 1 && !spot.Get<TagComponent>().active, "digging the soft earth gives a memory stone");
            std::string travel = s.TravelState();
            Scene c;
            CHECK(SceneSerializer::Load(c, AssetPath("levels/crypt.scene.json")), "the crypt loads");
            c.Start();
            c.ApplyTravel(travel);
            CHECK(c.CountItem("Memory stone") == 1 && c.QuestStatus("lake") == 1 && c.PlacePlayerAt("Crypt stairs"),
                  "going down to the crypt keeps the stones and the quest");
            Entity lever = c.FindByName("Old lever"), gate = c.FindByName("Iron gate");
            float y0 = gate.Transform().position.y;
            Entity cp = c.Player();
            cp.Transform().position = lever.Transform().position + glm::vec3(0, -0.6f, 1.2f);
            bool pulled = c.StartInteraction(cp, lever, 0);
            for (int i = 0; i < 150; ++i) c.Update(1.0f / 30.0f);
            CHECK(pulled && gate.Transform().position.y > y0 + 3.0f, "the lever raises the iron gate (%.1f -> %.1f)", y0, gate.Transform().position.y);
            std::vector<glm::vec3> down;
            bool way = c.LevelNavigation() && c.LevelNavigation()->FindPath({0, 0.1f, 6}, {0, -2.9f, 28}, down);
            CHECK(way && !down.empty() && down.back().y < -2.0f, "the crypt is mapped: a way down the stairs to the bell (%d points)", (int)down.size());
            // the Warden: at half health he calls the dead, when he falls the last stone is yours
            Entity warden = c.FindByName("The Warden");
            auto crypts = [&] { int n = 0; for (auto [h, tag] : c.Registry().view<TagComponent>().each()) n += tag.name == "Crypt dead" && tag.active; return n; };
            int before = crypts();
            float maxHp = warden.Get<HealthComponent>().maxHp;
            c.Hurt(warden, maxHp * 0.6f, "Physical", cp);
            for (int i = 0; i < 10; ++i) c.Update(1.0f / 30.0f);
            CHECK(crypts() == before + 2, "at half health the Warden calls two of the dead (%d -> %d)", before, crypts());
            c.Hurt(warden, maxHp, "Physical", cp);
            for (int i = 0; i < 10; ++i) c.Update(1.0f / 30.0f);
            CHECK(c.CountItem("Memory stone") == 2 && c.Flag("warden_down") > 0, "the Warden falls and leaves the last memory stone");
            // back at the lake with four stones: the shrine rings the bell, lifts the mist and ends the story
            s.ApplyTravel(c.TravelState());
            s.GiveItem("Memory stone"); s.GiveItem("Memory stone");
            Entity shrine = s.FindByName("Shrine of Ashmere");
            Entity sp = s.Player();
            sp.Transform().position = shrine.Transform().position + glm::vec3(0, 0.2f, -1.6f);
            float fog0 = s.environment.fogDensity;
            bool placing = s.StartInteraction(sp, shrine, 0);
            for (int i = 0; i < 24 * 30; ++i) s.Update(1.0f / 30.0f);
            CHECK(placing && s.CountItem("Memory stone") == 0 && s.QuestStatus("lake") == 2 && s.environment.fogDensity < fog0,
                  "the four stones at the shrine lift the mist and finish the story (fog %.4f -> %.4f)", fog0, s.environment.fogDensity);
            SetProjectRoot("");
        } else std::printf("(the sample game is not here: skipped)\n");
    }
    {   // 30. a .zip to share a game: written, read back, an unzip program agrees
        namespace fs = std::filesystem;
        std::printf("\n[zip]\n");
        fs::path d = fs::temp_directory_path() / "ember_zip_test";
        fs::remove_all(d);
        fs::create_directories(d / "in" / "assets");
        std::ofstream(d / "in" / "game.json") << "{\"name\": \"Zip test\"}";
        { std::ofstream big(d / "in" / "assets" / "level.json"); for (int i = 0; i < 4000; ++i) big << "{\"line\": " << i << "}\n"; }
        { std::ofstream bin(d / "in" / "assets" / "noise.png", std::ios::binary); for (int i = 0; i < 5000; ++i) bin.put((char)(i * 7919 % 251)); }
        std::string err;
        auto entries = ZipFolderEntries((d / "in").string(), "Zip test");
        bool ok = WriteZip((d / "game.zip").string(), entries, err);
        std::vector<std::string> names;
        bool listed = ListZip((d / "game.zip").string(), names);
        CHECK(ok && listed && names.size() == 3 && names[0] == "Zip test/assets/level.json", "zip written and read back (%d files) %s", (int)names.size(), err.c_str());
        CHECK(fs::file_size(d / "game.zip") < fs::file_size(d / "in" / "assets" / "level.json"), "text is squeezed (%d bytes)", (int)fs::file_size(d / "game.zip"));
#ifndef _WIN32
        if (std::system("command -v unzip >/dev/null 2>&1") == 0) {
            int rc = std::system(("cd '" + d.string() + "' && unzip -q -o game.zip -d out && cmp -s in/assets/level.json 'out/Zip test/assets/level.json' && cmp -s in/assets/noise.png 'out/Zip test/assets/noise.png'").c_str());
            CHECK(rc == 0, "unzip opens it and every byte matches");
        }
#endif
        fs::remove_all(d);
    }
    SetGameTexts(nullptr);
    SetGameLanguage("en");
    std::printf(g_failed ? "\n%d test(s) failed\n" : "\nall tests passed\n", g_failed);
    return g_failed ? 1 : 0;
}
