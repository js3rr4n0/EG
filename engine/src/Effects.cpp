// Particles, destruction, lifetimes, camera shake and cinematics for Scene.
#include "ember/Scene.h"
#include "ember/Assets.h"
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Noise.h"
#include "ember/Renderer.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>
#include <algorithm>
#include <cmath>

namespace ember {

// ============================================================== presets =====
const std::vector<std::string>& ParticlePresets() {
    static std::vector<std::string> p = {"Dust", "Smoke", "Fire", "Big Fire", "Embers", "Sparks", "Splash", "Fireflies", "Falling Leaves",
                                         "Rain", "Snow", "Mist", "Sun Dust", "Debris Dust", "Waterfall", "Portal"};
    return p;
}

void ApplyParticlePreset(ParticleEmitterComponent& e, const std::string& name) {
    ParticleEmitterComponent d;
    d.preset = name;
    if (name == "Smoke") {
        d.texture = "textures/fx/smoke.png"; d.rate = 12; d.lifetime = 5; d.speed = 0.8f; d.spread = 15;
        d.startSize = 0.4f; d.endSize = 2.5f; d.startColor = {0.35f, 0.33f, 0.3f, 0.6f}; d.endColor = {0.5f, 0.5f, 0.5f, 0.0f}; d.drag = 0.3f;
        d.wind = 0.8f;
    } else if (name == "Big Fire") {
        d.texture = "textures/fx/flame.png"; d.rate = 90; d.lifetime = 1.3f; d.lifetimeVariance = 0.4f; d.speed = 2.2f; d.spread = 14;
        d.spawnBox = {0.6f, 0.1f, 0.6f}; d.startSize = 1.1f; d.endSize = 0.2f; d.startColor = {1.0f, 0.62f, 0.22f, 1.0f};
        d.endColor = {1.0f, 0.18f, 0.04f, 0.0f}; d.additive = true; d.lit = false; d.spin = 90; d.wind = 0.35f; d.maxParticles = 300;
    } else if (name == "Embers") {
        d.texture = "textures/fx/glow.png"; d.rate = 26; d.lifetime = 2.8f; d.lifetimeVariance = 1.0f; d.speed = 2.5f; d.spread = 25;
        d.spawnBox = {0.4f, 0.1f, 0.4f}; d.startSize = 0.08f; d.endSize = 0.03f; d.startColor = {1.0f, 0.6f, 0.2f, 1.0f};
        d.endColor = {1.0f, 0.25f, 0.05f, 0.0f}; d.additive = true; d.lit = false; d.drag = 0.4f; d.wind = 1.2f; d.stretch = 0.5f;
    } else if (name == "Snow") {
        d.texture = "textures/fx/glow.png"; d.rate = 350; d.lifetime = 7.0f; d.speed = 1.2f; d.spread = 8; d.direction = {0.0f, -1, 0};
        d.spawnBox = {22, 0, 22}; d.startSize = 0.07f; d.endSize = 0.07f; d.startColor = {1.0f, 1.0f, 1.0f, 0.9f};
        d.endColor = {1.0f, 1.0f, 1.0f, 0.8f}; d.drag = 0.6f; d.maxParticles = 2500; d.spin = 0; d.wind = 1.0f; d.lit = true;
    } else if (name == "Sun Dust") {
        d.texture = "textures/fx/glow.png"; d.rate = 18; d.lifetime = 9.0f; d.speed = 0.05f; d.spread = 180; d.spawnBox = {6, 2.5f, 6};
        d.startSize = 0.04f; d.endSize = 0.04f; d.startColor = {1.0f, 0.95f, 0.8f, 0.7f}; d.endColor = {1.0f, 0.95f, 0.8f, 0.0f};
        d.drag = 0.0f; d.maxParticles = 160; d.lit = true; d.additive = true; d.wind = 0.15f;
    } else if (name == "Waterfall") {
        d.texture = "textures/fx/smoke.png"; d.rate = 70; d.lifetime = 1.6f; d.speed = 1.0f; d.spread = 10; d.direction = {0, -1, 0};
        d.spawnBox = {1.2f, 0.1f, 0.1f}; d.gravity = 0.7f; d.startSize = 0.5f; d.endSize = 1.8f; d.startColor = {0.85f, 0.92f, 0.95f, 0.7f};
        d.endColor = {0.9f, 0.95f, 1.0f, 0.0f}; d.drag = 0.2f; d.stretch = 0.3f;
    } else if (name == "Fire") {
        d.texture = "textures/fx/flame.png"; d.rate = 40; d.lifetime = 0.9f; d.lifetimeVariance = 0.3f; d.speed = 1.4f; d.spread = 12;
        d.spawnBox = {0.15f, 0.0f, 0.15f}; d.startSize = 0.45f; d.endSize = 0.1f; d.startColor = {1.0f, 0.65f, 0.25f, 1.0f};
        d.endColor = {1.0f, 0.2f, 0.05f, 0.0f}; d.additive = true; d.lit = false; d.spin = 90; d.wind = 0.3f;
    } else if (name == "Sparks") {
        d.texture = "textures/fx/glow.png"; d.rate = 40; d.lifetime = 1.3f; d.speed = 4; d.spread = 35; d.gravity = 0.5f;
        d.startSize = 0.09f; d.endSize = 0.03f; d.startColor = {1.0f, 0.75f, 0.35f, 1.0f}; d.endColor = {1.0f, 0.3f, 0.1f, 0.0f};
        d.additive = true; d.lit = false; d.drag = 0.2f; d.stretch = 0.8f;
    } else if (name == "Splash") {
        d.texture = "textures/fx/droplet.png"; d.rate = 0; d.burst = 60; d.loop = false; d.duration = 0.1f; d.lifetime = 1.0f; d.speed = 4.5f;
        d.spread = 35; d.gravity = 1.0f; d.startSize = 0.18f; d.endSize = 0.05f; d.startColor = {0.85f, 0.92f, 0.95f, 0.85f};
        d.endColor = {0.8f, 0.9f, 1.0f, 0.0f}; d.drag = 0.1f; d.destroyWhenDone = true;
    } else if (name == "Fireflies") {
        d.texture = "textures/fx/glow.png"; d.rate = 10; d.lifetime = 6; d.speed = 0.3f; d.spread = 180; d.spawnBox = {8, 1.2f, 8};
        d.startSize = 0.12f; d.endSize = 0.12f; d.startColor = {1.0f, 0.9f, 0.4f, 1.0f}; d.endColor = {0.8f, 1.0f, 0.3f, 0.0f};
        d.additive = true; d.lit = false; d.drag = 0.0f; d.maxParticles = 160;
    } else if (name == "Falling Leaves") {
        d.texture = "textures/fx/leaf.png"; d.rate = 5; d.lifetime = 9; d.speed = 0.3f; d.spread = 180; d.spawnBox = {10, 1, 10};
        d.gravity = 0.04f; d.startSize = 0.24f; d.endSize = 0.24f; d.startColor = {1, 1, 1, 1}; d.endColor = {1, 1, 1, 0};
        d.spin = 120; d.drag = 1.0f; d.maxParticles = 80; d.wind = 1.5f;
    } else if (name == "Rain") {
        d.texture = "textures/fx/raindrop.png"; d.rate = 600; d.lifetime = 1.2f; d.speed = 14; d.spread = 3; d.direction = {0.1f, -1, 0};
        d.spawnBox = {20, 0, 20}; d.startSize = 0.035f; d.endSize = 0.035f; d.startColor = {0.78f, 0.84f, 0.9f, 0.42f};
        d.endColor = {0.78f, 0.84f, 0.9f, 0.35f}; d.drag = 0; d.maxParticles = 3000; d.spin = 0; d.wind = 0.6f; d.stretch = 1.0f;
        d.lit = true; d.lifetimeVariance = 0.2f; d.speedVariance = 2.0f;
    } else if (name == "Portal") {   // sparks drifting toward the middle of a portal ring
        d.texture = "textures/fx/glow.png"; d.rate = 70; d.lifetime = 1.1f; d.lifetimeVariance = 0.3f; d.speed = 0.5f; d.speedVariance = 0.3f;
        d.spread = 180; d.direction = {0, 0, 1}; d.spawnBox = {2.2f, 2.2f, 0.1f}; d.startSize = 0.09f; d.endSize = 0.0f; d.gravity = 0.0f;
        d.startColor = {0.6f, 0.8f, 1.0f, 1.0f}; d.endColor = {0.4f, 0.3f, 1.0f, 0.0f}; d.drag = 1.5f; d.maxParticles = 200;
        d.additive = true; d.lit = false;
    } else if (name == "Rain Near") {   // the drops right in front of the camera: thinner, more of them
        d.texture = "textures/fx/raindrop.png"; d.rate = 500; d.lifetime = 0.7f; d.lifetimeVariance = 0.1f; d.speed = 15; d.speedVariance = 2.5f;
        d.spread = 2; d.direction = {0.1f, -1, 0}; d.spawnBox = {6, 0, 6}; d.startSize = 0.016f; d.endSize = 0.016f;
        d.startColor = {0.85f, 0.9f, 0.95f, 0.5f}; d.endColor = {0.85f, 0.9f, 0.95f, 0.45f}; d.drag = 0; d.maxParticles = 1200;
        d.spin = 0; d.wind = 0.6f; d.stretch = 0.8f; d.lit = true;
    } else if (name == "Rain Splash") {   // the little crown a drop makes on the ground
        d.texture = "textures/fx/splash.png"; d.rate = 0; d.lifetime = 0.2f; d.lifetimeVariance = 0.05f; d.speed = 0; d.speedVariance = 0;
        d.startSize = 0.05f; d.endSize = 0.16f; d.startColor = {0.85f, 0.9f, 0.95f, 0.6f}; d.endColor = {0.85f, 0.9f, 0.95f, 0.0f};
        d.drag = 0; d.maxParticles = 600; d.spin = 0; d.lit = true;
    } else if (name == "Rain Bounce") {   // droplets thrown up by the splash
        d.texture = "textures/fx/droplet.png"; d.rate = 0; d.lifetime = 0.32f; d.lifetimeVariance = 0.08f; d.speed = 0; d.speedVariance = 0;
        d.gravity = 1.0f; d.startSize = 0.012f; d.endSize = 0.01f; d.startColor = {0.85f, 0.9f, 0.95f, 0.7f}; d.endColor = {0.85f, 0.9f, 0.95f, 0.0f};
        d.drag = 0; d.maxParticles = 1500; d.spin = 0; d.lit = true; d.stretch = 0.6f;
    } else if (name == "Mist") {
        d.texture = "textures/fx/smoke.png"; d.rate = 3; d.lifetime = 14; d.speed = 0.15f; d.spread = 90; d.spawnBox = {12, 0.3f, 12};
        d.startSize = 4; d.endSize = 7; d.startColor = {0.9f, 0.95f, 0.85f, 0.0f}; d.endColor = {0.9f, 0.95f, 0.85f, 0.0f};
        d.maxParticles = 40; d.spin = 5; d.wind = 0.4f;
    } else if (name == "Debris Dust") {
        d.texture = "textures/fx/smoke.png"; d.rate = 0; d.burst = 45; d.loop = false; d.duration = 0.1f; d.lifetime = 3.5f;
        d.lifetimeVariance = 1.5f; d.speed = 3.0f; d.spread = 70; d.spawnBox = {0.8f, 0.6f, 0.8f}; d.startSize = 0.8f; d.endSize = 3.5f;
        d.startColor = {0.55f, 0.5f, 0.42f, 0.75f}; d.endColor = {0.6f, 0.57f, 0.5f, 0.0f}; d.drag = 2.0f; d.gravity = 0.03f;
        d.destroyWhenDone = true;
    } else {   // Dust
        d.preset = "Dust";
        d.texture = "textures/fx/smoke.png"; d.rate = 8; d.lifetime = 3; d.speed = 0.4f; d.spread = 60; d.spawnBox = {0.5f, 0.1f, 0.5f};
        d.startSize = 0.3f; d.endSize = 1.4f; d.startColor = {0.6f, 0.55f, 0.45f, 0.5f}; d.endColor = {0.6f, 0.55f, 0.45f, 0.0f};
    }
    e = d;
}

// ============================================================ particles =====
struct Particle { glm::vec3 pos, vel; float age, life, size, rot, spin; };
struct Scene::ParticleState {
    std::vector<Particle> p;
    std::vector<ParticleInstance> draw;
    float accum = 0.0f, age = 0.0f;
    uint32_t rng = 1;
    bool started = false;
    float Rand() { rng = noise::Hash(rng + 0x9e3779b9u); return noise::Rand01(rng); }
};

void Scene::EmitParticle(Entity emitter, const glm::vec3& position, const glm::vec3& velocity) {
    if (!emitter || !emitter.Has<ParticleEmitterComponent>()) return;
    auto& em = emitter.Get<ParticleEmitterComponent>();
    auto& st = m_particles[emitter.Handle()];
    if (!st) { st = std::make_shared<ParticleState>(); st->rng = (uint32_t)entt::to_integral(emitter.Handle()) * 7919u + 13u; }
    if ((int)st->p.size() >= em.maxParticles) return;
    Particle p;
    p.pos = position;
    p.vel = velocity;
    p.age = 0.0f;
    p.life = std::max(0.05f, em.lifetime + (st->Rand() * 2 - 1) * em.lifetimeVariance);
    p.size = 0.75f + st->Rand() * 0.5f;
    p.rot = st->Rand() * 6.2831f;
    p.spin = glm::radians(em.spin) * (st->Rand() * 2 - 1);
    st->p.push_back(p);
    st->started = true;
}

void Scene::UpdateParticles(float dt) {
    std::vector<entt::entity> finished;
    for (auto [e, em, tf, tag] : m_registry.view<ParticleEmitterComponent, TransformComponent, TagComponent>().each()) {
        auto& st = m_particles[e];
        if (!st) { st = std::make_shared<ParticleState>(); st->rng = (uint32_t)entt::to_integral(e) * 7919u + 13u; }
        if (!tag.active) continue;
        st->age += dt;
        glm::quat q(glm::radians(tf.rotation));
        glm::vec3 dir = glm::normalize(q * (glm::length(em.direction) > 0 ? em.direction : glm::vec3(0, 1, 0)));
        auto spawn = [&]() {
            if ((int)st->p.size() >= em.maxParticles) return;
            Particle p;
            glm::vec3 off((st->Rand() * 2 - 1) * em.spawnBox.x, (st->Rand() * 2 - 1) * em.spawnBox.y, (st->Rand() * 2 - 1) * em.spawnBox.z);
            p.pos = tf.position + q * (off * tf.scale);
            // random direction inside the cone
            float cosA = std::cos(glm::radians(std::min(em.spread, 180.0f)));
            float z = cosA + (1.0f - cosA) * st->Rand();
            float phi = st->Rand() * 6.2831f;
            float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
            glm::vec3 local(r * std::cos(phi), z, r * std::sin(phi));
            glm::quat toDir = glm::rotation(glm::vec3(0, 1, 0), dir);
            p.vel = toDir * local * (em.speed + (st->Rand() * 2 - 1) * em.speedVariance);
            p.age = 0;
            p.life = std::max(0.05f, em.lifetime + (st->Rand() * 2 - 1) * em.lifetimeVariance);
            p.size = 0.75f + st->Rand() * 0.5f;
            p.rot = st->Rand() * 6.2831f;
            p.spin = glm::radians(em.spin) * (st->Rand() * 2 - 1);
            st->p.push_back(p);
        };
        bool active = em.emitting && (em.duration <= 0.0f || st->age <= em.duration);
        if (!em.loop && em.duration <= 0.0f && st->started && em.rate <= 0.0f) active = false;
        if (active) {
            if (!st->started) for (int i = 0; i < em.burst; ++i) spawn();
            st->accum += em.rate * Renderer::Settings().particleDensity * dt;
            while (st->accum >= 1.0f) { spawn(); st->accum -= 1.0f; }
        }
        st->started = true;
        glm::vec3 g = gravity * em.gravity;
        glm::vec3 windAcc(0.0f);
        if (em.wind > 0.0f) {
            Environment env = EffectiveEnvironment();
            glm::vec2 wd = glm::length(env.windDirection) > 1e-4f ? glm::normalize(env.windDirection) : glm::vec2(1, 0);
            float gust = 0.7f + 0.3f * std::sin(st->age * 0.9f) * std::sin(st->age * 0.37f + 1.0f);
            windAcc = glm::vec3(wd.x, 0.0f, wd.y) * env.windStrength * em.wind * gust * 2.0f;
        }
        for (auto& p : st->p) {
            p.age += dt;
            p.vel += (g + windAcc) * dt;
            p.vel *= 1.0f / (1.0f + em.drag * dt);
            if (em.preset == "Fireflies" || em.preset == "Falling Leaves") {   // gentle wandering
                p.vel += glm::vec3(std::sin(p.age * 1.7f + p.rot * 5.0f), std::sin(p.age * 1.3f + p.rot) * 0.4f, std::cos(p.age * 1.5f + p.rot * 3.0f)) * dt * 0.8f;
            }
            p.pos += p.vel * dt;
            p.rot += p.spin * dt;
        }
        st->p.erase(std::remove_if(st->p.begin(), st->p.end(), [](const Particle& p) { return p.age >= p.life; }), st->p.end());
        if (em.destroyWhenDone && !active && st->p.empty() && st->started) finished.push_back(e);
    }
    for (auto e : finished) { m_particles.erase(e); if (m_running) m_pendingDestroy.push_back(e); else m_registry.destroy(e); }
    // drop states of removed emitters
    for (auto it = m_particles.begin(); it != m_particles.end();)
        if (!m_registry.valid(it->first) || !m_registry.all_of<ParticleEmitterComponent>(it->first)) it = m_particles.erase(it); else ++it;
}

void Scene::SubmitParticles() {
    for (auto [e, em, tag] : m_registry.view<ParticleEmitterComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        auto it = m_particles.find(e);
        if (it == m_particles.end() || it->second->p.empty()) continue;
        auto& st = *it->second;
        st.draw.resize(st.p.size());
        for (size_t i = 0; i < st.p.size(); ++i) {
            auto& p = st.p[i];
            float t = p.age / p.life;
            float fadeIn = std::min(1.0f, p.age * 6.0f);
            glm::vec4 col = glm::mix(em.startColor, em.endColor, t);
            if (em.preset == "Mist") col.a = 0.18f * std::sin(t * 3.1416f);
            if (em.preset == "Fireflies") col.a *= 0.5f + 0.5f * std::sin(p.age * 6.0f + p.rot * 10.0f);
            col.a *= fadeIn;
            st.draw[i] = {glm::vec4(p.pos, glm::mix(em.startSize, em.endSize, t) * p.size), col, p.rot, glm::vec4(p.vel, em.stretch)};
        }
        Renderer::SubmitParticles(Assets::GetTexture(em.texture).get(), em.additive, em.lit, st.draw.data(), (int)st.draw.size());
    }
}

Entity Scene::SpawnEffect(const std::string& preset, const glm::vec3& pos, float scale) {
    Entity fx = CreateEntity(preset + " FX");
    fx.Transform().position = pos;
    fx.Transform().scale = glm::vec3(scale);
    auto& em = fx.Add<ParticleEmitterComponent>();
    ApplyParticlePreset(em, preset);
    em.startSize *= scale; em.endSize *= scale; em.speed *= std::sqrt(scale);
    if (em.loop && !em.destroyWhenDone) { em.duration = 1.0f; em.destroyWhenDone = true; }
    return fx;
}

// ============================================================ destruction ===
void Scene::Break(Entity e, const glm::vec3& point, float force) {
    if (!e.Valid()) return;
    for (auto& b : m_breaks) if (b.e == e.Handle()) return;
    m_breaks.push_back({e.Handle(), point, force});
}

void Scene::ProcessBreaks() {
    auto fx = std::move(m_effectQueue);
    m_effectQueue.clear();
    for (auto& [preset, p] : fx) {
        SpawnEffect(preset, glm::vec3(p), p.w);
        if (preset == "Splash") Audio::Play("sounds/splash.wav", std::min(1.0f, p.w * 0.6f));
    }
    auto breaks = std::move(m_breaks);
    m_breaks.clear();
    for (auto& br : breaks) {
        if (!m_registry.valid(br.e)) continue;
        Entity e(br.e, this);
        DestructibleComponent def;
        auto* dc = e.TryGet<DestructibleComponent>();
        const DestructibleComponent& d = dc ? *dc : def;
        float force = br.force > 0 ? br.force : d.force;
        auto tf = e.Transform();
        MeshRendererComponent mr;
        if (auto* m = e.TryGet<MeshRendererComponent>()) mr = *m;
        mr.mesh = mr.mesh == "Cylinder" ? "Cylinder" : "Cube";
        // chunk counts follow the proportions of the object (a long wall breaks into more pieces along its length)
        glm::vec3 sz = glm::abs(tf.scale);
        float unit = std::max({sz.x, sz.y, sz.z}) / std::max(d.pieces, 1);
        glm::ivec3 n = glm::clamp(glm::ivec3(glm::ceil(sz / std::max(unit, 0.05f))), glm::ivec3(1), glm::ivec3(6));
        uint32_t rng = (uint32_t)entt::to_integral(br.e) * 2654435761u;
        auto rnd = [&]() { rng = noise::Hash(rng + 1); return noise::Rand01(rng); };
        glm::mat4 world = tf.Matrix();
        glm::quat q(glm::radians(tf.rotation));
        int made = 0;
        for (int i = 0; i < n.x; ++i)
            for (int j = 0; j < n.y; ++j)
                for (int k = 0; k < n.z; ++k) {
                    glm::vec3 cell(1.0f / n.x, 1.0f / n.y, 1.0f / n.z);
                    glm::vec3 local = glm::vec3(-0.5f) + (glm::vec3(i, j, k) + 0.5f) * cell;
                    local += (glm::vec3(rnd(), rnd(), rnd()) - 0.5f) * cell * 0.25f;
                    glm::vec3 wp = glm::vec3(world * glm::vec4(local, 1.0f));
                    Entity f = CreateEntity("Debris");
                    f.Get<TagComponent>().tag = "Debris";
                    f.Transform().position = wp;
                    f.Transform().rotation = tf.rotation + (glm::vec3(rnd(), rnd(), rnd()) - 0.5f) * 20.0f;
                    f.Transform().scale = sz * cell * glm::vec3(0.8f + rnd() * 0.25f, 0.8f + rnd() * 0.25f, 0.8f + rnd() * 0.25f);
                    auto& m = f.Add<MeshRendererComponent>(mr);
                    m.mesh = "Cube";
                    auto& rb = f.Add<RigidBodyComponent>();
                    rb.freezeRotation = false;
                    rb.restitution = 0.15f;
                    rb.friction = 0.7f;
                    rb.buoyancy = 0.4f;
                    rb.mass = f.Transform().scale.x * f.Transform().scale.y * f.Transform().scale.z * 2.4f;
                    glm::vec3 away = wp - br.point;
                    float dist = std::max(glm::length(away), 0.3f);
                    rb.velocity = away / dist * force * (0.6f + rnd() * 0.6f) / std::max(1.0f, dist * 0.5f) + glm::vec3(0, force * 0.35f * rnd(), 0);
                    rb.angularVelocity = (glm::vec3(rnd(), rnd(), rnd()) - 0.5f) * 500.0f;
                    f.Add<BoxColliderComponent>();
                    auto& life = f.Add<LifetimeComponent>();
                    life.remaining = d.debrisLifetime * (0.8f + rnd() * 0.4f);
                    ++made;
                }
        // small chips for a richer, more cinematic break
        for (int c = 0; c < 10; ++c) {
            glm::vec3 local = glm::vec3(rnd(), rnd(), rnd()) - 0.5f;
            Entity f = CreateEntity("Chip");
            f.Get<TagComponent>().tag = "Debris";
            f.Transform().position = glm::vec3(world * glm::vec4(local, 1.0f));
            f.Transform().scale = glm::vec3(0.08f + rnd() * 0.12f) * std::min(1.0f, unit * 2.0f);
            auto& m = f.Add<MeshRendererComponent>(mr);
            m.mesh = "Cube";
            m.castShadows = false;
            auto& rb = f.Add<RigidBodyComponent>();
            rb.freezeRotation = false;
            rb.restitution = 0.3f;
            rb.ignoreDynamic = true;
            glm::vec3 away = glm::normalize(f.Transform().position - br.point + glm::vec3(0, 0.3f, 0));
            rb.velocity = away * force * (1.0f + rnd()) + glm::vec3(0, 2.0f + rnd() * 3.0f, 0);
            rb.angularVelocity = (glm::vec3(rnd(), rnd(), rnd()) - 0.5f) * 900.0f;
            f.Add<SphereColliderComponent>().radius = 0.5f;
            f.Add<LifetimeComponent>().remaining = 4.0f + rnd() * 3.0f;
        }
        if (d.dust) SpawnEffect("Debris Dust", tf.position, std::max(1.0f, std::min(3.0f, glm::length(sz) * 0.35f)));
        if (!d.sound.empty()) Audio::Play(d.sound, 0.9f);
        Shake(std::min(1.0f, force * 0.06f + glm::length(sz) * 0.05f));
        EMBER_INFO("'%s' broke into %d pieces", e.Name().c_str(), made + 10);
        if (m_running) { m_pendingDestroy.push_back(br.e); } else m_registry.destroy(br.e);
    }
}

// ======================================================== lifetimes/shake ===
void Scene::UpdateEffects(float dt) {
    std::vector<entt::entity> dead;
    for (auto [e, life, tf] : m_registry.view<LifetimeComponent, TransformComponent>().each()) {
        if (life.startScale == glm::vec3(0.0f)) life.startScale = tf.scale;
        life.remaining -= dt;
        if (life.shrink && life.remaining < 1.0f) tf.scale = life.startScale * std::max(life.remaining, 0.0f);
        if (life.remaining <= 0.0f) dead.push_back(e);
    }
    for (auto e : dead) m_pendingDestroy.push_back(e);
    cameraShake = std::max(0.0f, cameraShake - dt * 1.5f);
    m_shakeTime += dt;
    // cinematic playback
    if (m_cinematic != entt::null && m_registry.valid(m_cinematic)) {
        auto& c = m_registry.get<CinematicComponent>(m_cinematic);
        c.time += dt;
        if (c.time >= c.duration) {
            if (c.loop) c.time = std::fmod(c.time, std::max(c.duration, 0.01f));
            else StopCinematic();
        }
    }
}

// ============================================================ cinematics ====
void Scene::PlayCinematic(Entity e) {
    if (!e || !e.Has<CinematicComponent>()) return;
    auto& c = e.Get<CinematicComponent>();
    c.playing = true;
    c.time = 0.0f;
    m_cinematic = e.Handle();
}

void Scene::StopCinematic() {
    if (m_cinematic != entt::null && m_registry.valid(m_cinematic)) m_registry.get<CinematicComponent>(m_cinematic).playing = false;
    m_cinematic = entt::null;
}

Entity Scene::ActiveCinematic() {
    if (m_cinematic != entt::null && m_registry.valid(m_cinematic)) return {m_cinematic, this};
    return {};
}

RenderCamera Scene::EvaluateCinematic(const CinematicComponent& c, float t, int w, int h) {
    RenderCamera rc;
    float aspect = (float)std::max(w, 1) / (float)std::max(h, 1);
    if (c.keys.empty()) {
        rc.projection = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 900.0f);
        return rc;
    }
    std::vector<CameraKey> k = c.keys;
    std::sort(k.begin(), k.end(), [](const CameraKey& a, const CameraKey& b) { return a.time < b.time; });
    CameraKey a = k.front(), b = k.front();
    float f = 0.0f;
    size_t i1 = 0;
    if (t <= k.front().time) { a = b = k.front(); }
    else if (t >= k.back().time) { a = b = k.back(); i1 = k.size() - 1; }
    else {
        while (i1 + 1 < k.size() && k[i1 + 1].time < t) ++i1;
        a = k[i1]; b = k[i1 + 1];
        f = (t - a.time) / std::max(b.time - a.time, 1e-4f);
    }
    float s = f * f * (3.0f - 2.0f * f);   // ease in/out
    // Catmull-Rom position through neighbouring keys for smooth camera paths
    glm::vec3 p0 = k[i1 > 0 ? i1 - 1 : i1].position, p1 = a.position, p2 = b.position;
    glm::vec3 p3 = k[std::min(i1 + 2, k.size() - 1)].position;
    float u = f;
    glm::vec3 pos = 0.5f * ((2.0f * p1) + (-p0 + p2) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u * u + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u * u * u);
    glm::quat qa(glm::radians(a.rotation)), qb(glm::radians(b.rotation));
    glm::quat q = glm::slerp(qa, qb, s);
    float fov = glm::mix(a.fov, b.fov, s);
    rc.position = pos;
    rc.view = glm::inverse(glm::translate(glm::mat4(1.0f), pos) * glm::toMat4(q));
    rc.projection = glm::perspective(glm::radians(fov), aspect, 0.1f, 900.0f);
    rc.farClip = 900.0f;
    rc.focusDistance = glm::mix(a.focusDistance, b.focusDistance, s);
    rc.aperture = glm::mix(a.aperture, b.aperture, s);
    return rc;
}

} // namespace ember
