// Water life: a school of fish that swims under the surface, keeps together and darts away from the player.
#include <ember/Ember.h>

#include <glm/gtc/constants.hpp>
#include <cmath>
#include <vector>

using namespace ember;

namespace {
float Rnd(uint32_t& s) { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.0f; }
}

class FishSchool : public Script {
public:
    struct Fish { Entity e; glm::vec3 pos, vel; float phase, size, bottom = -1e9f; };
    std::vector<Fish> fish;
    glm::vec3 center{0.0f}, goal{0.0f};
    float goalTimer = 0.0f;
    uint32_t rng = 7;
    size_t probe = 0;

    void OnCreate() override {
        center = goal = Transform().position;
        rng = (uint32_t)entity.ID() | 1u;
        int n = PI("count");
        glm::vec4 col = PC("color");
        for (int i = 0; i < n; ++i) {
            Fish f;
            f.e = World().CreateEntity("__fish");
            f.e.Get<TagComponent>().tag = "__internal";
            auto& mr = f.e.Add<MeshRendererComponent>();
            mr.mesh = "Fish";
            float tint = 0.85f + Rnd(rng) * 0.3f;
            mr.color = glm::vec4(glm::vec3(col) * tint, 1.0f);
            mr.castShadows = false;
            f.size = P("size") * (0.75f + Rnd(rng) * 0.5f);
            f.e.Transform().scale = glm::vec3(f.size);
            f.pos = center + glm::vec3((Rnd(rng) - 0.5f) * 3.0f, -Rnd(rng) * 0.6f, (Rnd(rng) - 0.5f) * 3.0f);
            f.vel = glm::vec3(Rnd(rng) - 0.5f, 0.0f, Rnd(rng) - 0.5f);
            f.phase = Rnd(rng) * 6.28f;
            fish.push_back(f);
        }
    }

    void OnUpdate(float dt) override {
        Scene& w = World();
        float level = center.y + 0.5f;
        bool water = w.WaterLevel(center.x, center.z, level);
        float radius = P("radius"), speed = P("speed");
        // the school wanders to a new spot every few seconds
        goalTimer -= dt;
        if (goalTimer <= 0.0f) {
            goalTimer = 3.0f + Rnd(rng) * 4.0f;
            float a = Rnd(rng) * glm::two_pi<float>(), r = Rnd(rng) * radius * 0.7f;
            goal = Transform().position + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
        }
        glm::vec3 avg(0.0f);
        for (auto& f : fish) avg += f.pos;
        if (!fish.empty()) avg /= (float)fish.size();
        Entity player = w.Player();
        glm::vec3 pp = player ? player.Transform().position : glm::vec3(1e9f);
        for (size_t i = 0; i < fish.size(); ++i) {
            Fish& f = fish[i];
            if (!f.e.Valid()) continue;
            glm::vec3 steer = (goal - f.pos) * 0.15f + (avg - f.pos) * 0.4f;   // go somewhere, stay together
            for (size_t j = 0; j < fish.size(); ++j) {   // but not too close
                if (i == j) continue;
                glm::vec3 d = f.pos - fish[j].pos;
                float l = glm::length(d);
                if (l < 0.45f && l > 1e-4f) steer += d / l * (0.45f - l) * 6.0f;
            }
            glm::vec3 away = f.pos - pp;
            away.y = 0.0f;
            float pd = glm::length(away);
            bool scared = pd < P("fear") && pd > 1e-3f;
            if (scared) steer += away / pd * 12.0f;
            // stay under the surface and above the bottom
            float top = (water ? level : center.y + 0.5f) - 0.25f;
            float floor = top - P("depth") - 1.0f;
            if (i == probe % fish.size()) {   // one fish per frame looks for the bottom (ground, rocks, boats...)
                Scene::RayHit hit;
                f.bottom = w.Raycast(glm::vec3(f.pos.x, top + 0.3f, f.pos.z), {0, -1, 0}, 60.0f, hit) ? hit.point.y : -1e9f;
                float g;
                if (w.TerrainHeight(f.pos.x, f.pos.z, g)) f.bottom = std::max(f.bottom, g);
            }
            floor = std::max(floor, f.bottom + 0.15f);
            if (floor > top - 0.05f) floor = top - 0.05f;
            float wantY = glm::mix(floor, top, 0.45f + 0.3f * std::sin(f.phase * 0.3f));
            steer.y += (wantY - f.pos.y) * 2.0f;
            if (f.pos.y > top) steer.y -= 6.0f;
            f.vel += steer * dt;
            float maxV = speed * (scared ? 3.0f : 1.0f);
            float v = glm::length(f.vel);
            if (v > maxV) f.vel *= maxV / v;
            if (v < speed * 0.3f) f.vel += glm::vec3(std::sin(f.phase), 0.0f, std::cos(f.phase)) * speed * 0.2f;
            f.pos += f.vel * dt;
            f.pos.y = glm::clamp(f.pos.y, floor, top);
            f.phase += dt * (6.0f + glm::length(f.vel) * 6.0f);
            // face the way it swims, with a little body wiggle
            glm::vec3 d = glm::length(f.vel) > 1e-3f ? glm::normalize(f.vel) : glm::vec3(0, 0, -1);
            auto& t = f.e.Transform();
            t.position = f.pos;
            t.rotation = glm::vec3(glm::degrees(std::asin(glm::clamp(d.y, -0.6f, 0.6f))),
                                   glm::degrees(std::atan2(-d.x, -d.z)) + std::sin(f.phase) * 9.0f, 0.0f);
            if (scared && pd < 2.0f && water && Rnd(rng) < dt * 2.0f) Renderer::AddWaterRipple({f.pos.x, level, f.pos.z}, 0.3f, 0.4f);
        }
        center = avg;
        ++probe;
    }
};
EMBER_BEHAVIOUR(FishSchool,
    BehaviourInfo("Fish school", "World",
                  "A school of fish swimming under the water surface around this object. They stay together, wander and dart away "
                  "when the player comes close. Put it inside a lake, a pond or the sea.", "fish")
        .Int("count", "Fish", 14, 1, 120)
        .Float("radius", "Swimming area", 6.0f, 1.0f, 60.0f, "Metres around the object")
        .Float("depth", "Depth", 1.0f, 0.1f, 20.0f, "How deep they can go below the surface")
        .Float("speed", "Speed", 1.2f, 0.1f, 6.0f, "Metres per second")
        .Float("size", "Size", 1.0f, 0.3f, 4.0f)
        .Float("fear", "Scared at", 3.0f, 0.0f, 15.0f, "Distance at which the player scares them")
        .Color("color", "Colour", {0.85f, 0.62f, 0.32f, 1.0f}))
