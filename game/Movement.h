#pragma once
// Movement helpers shared by the player characters.
#include "Common.h"

namespace ember::game {
// Shared: walk / run / jump / swim / fall / land / break / get into vehicles.


struct MoveState {
    float speed = 0.0f, airTime = 0.0f, coyote = 0.0f, jumpBuffer = 0.0f, landTimer = 0.0f, fallSpeed = 0.0f;
    int jumpsUsed = 0;
    bool swimming = false;
};

inline void UpdateWaterAndLanding(Scene& w, Entity e, RigidBodyComponent& rb, MoveState& m, float dt, bool canSwim, float& waterLevel) {
    auto& tf = e.Transform();
    float level = 0.0f;
    bool inWater = canSwim && w.WaterLevel(tf.position.x, tf.position.z, level) && level - tf.position.y > 1.1f;
    m.swimming = inWater;
    waterLevel = level;
    if (!rb.grounded && !m.swimming) { m.airTime += dt; m.fallSpeed = std::max(m.fallSpeed, -rb.velocity.y); }
    else {
        if (m.airTime > 0.35f && m.fallSpeed > 6.0f) {
            m.landTimer = 0.35f;
            w.SpawnEffect("Debris Dust", tf.position + glm::vec3(0, 0.1f, 0), 0.5f);
            Audio::Play("sounds/land.wav", 0.6f);
            if (m.fallSpeed > 13.0f) w.Shake(0.35f);
            if (m.fallSpeed > 22.0f) w.Damage(e, (m.fallSpeed - 22.0f) * 6.0f);   // long falls hurt
        }
        m.airTime = 0.0f; m.fallSpeed = 0.0f; m.jumpsUsed = 0;
    }
    m.landTimer -= dt;
}

// "F  Drive" near a vehicle; returns true if the character got in.
inline bool TryEnterVehicle(Scene& w, Entity e) {
    Entity car = NearestWith(w, "Vehicle", e.Transform().position, 3.5f, e);
    const char* type = "Vehicle";
    Entity mount = NearestWith(w, "Mount", e.Transform().position, 3.0f, e);
    if (mount && (!car || glm::distance(mount.Transform().position, e.Transform().position) < glm::distance(car.Transform().position, e.Transform().position))) {
        car = mount; type = "Mount";
    }
    if (!car) return false;
    auto* v = FindBehaviour<Driveable>(car, type);
    if (!v || v->occupied) return false;
    w.hudPrompt = std::string("F   ") + (type[0] == 'M' ? "Ride" : "Drive");
    if (!Input::KeyPressed(Key::F)) return false;
    v->Enter(e);
    return true;
}

// Breakable things in front of the character: prompt + strike.
inline Entity FindBreakable(Scene& w, Entity self, float facing) {
    Entity best;
    float bestD = 2.6f;
    glm::vec3 p = self.Transform().position + glm::vec3(0, 1, 0);
    glm::vec3 fwd = YawForward(facing);
    for (auto [e, d, tf, tag] : w.Registry().view<DestructibleComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        glm::vec3 half = glm::abs(tf.scale) * 0.5f;
        glm::vec3 closest = glm::clamp(p, tf.position - half, tf.position + half);
        float dist = glm::length(closest - p);
        glm::vec3 to = tf.position - p; to.y = 0.0f;
        if (dist < bestD && glm::dot(glm::normalize(to + glm::vec3(1e-4f)), fwd) > -0.2f) { bestD = dist; best = {e, &w}; }
    }
    return best;
}

inline const char* kAnimTip = "Name (or part of the name) of the clip in your model. Mixamo clips work too.";




} // namespace ember::game
