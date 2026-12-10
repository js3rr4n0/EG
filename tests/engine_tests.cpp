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
    std::printf(g_failed ? "\n%d test(s) failed\n" : "\nall tests passed\n", g_failed);
    return g_failed ? 1 : 0;
}
