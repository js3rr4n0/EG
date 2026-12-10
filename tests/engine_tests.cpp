// Headless engine tests (no window / GPU needed): physics, triggers, scripts, serialization.
#include <ember/Ember.h>
#include <cmath>
#include <cstdio>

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
        coin.Add<ScriptComponent>().className = "Coin";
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
        e.Add<ScriptComponent>().className = "Spinner";
        std::string json = SceneSerializer::ToString(a);
        Scene b;
        bool ok = SceneSerializer::FromString(b, json);
        Entity t = b.FindByName("Thing");
        CHECK(ok && t && t.Transform().position == glm::vec3(1, 2, 3) && t.Get<MeshRendererComponent>().color.g == 0.2f &&
              t.Get<ScriptComponent>().className == "Spinner" && t.ID() == e.ID(), "scene serializes and loads back");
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
    std::printf(g_failed ? "\n%d test(s) failed\n" : "\nall tests passed\n", g_failed);
    return g_failed ? 1 : 0;
}
