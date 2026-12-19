// Open-world simulation: time of day, weather (rain, snow, fog, storms), spreading fire,
// cloth and hair physics, and the infinite ocean.
#include "ember/Scene.h"
#include "ember/Assets.h"
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Noise.h"
#include "ember/Renderer.h"
#include "ember/Shapes.h"
#include "ember/Terrain.h"

#include <algorithm>
#include <cmath>
#include <glm/gtx/quaternion.hpp>

namespace ember {

// ================================================================== ocean ====
// Shared with the water shader (kOceanCommon): sum of four wind-aligned sine waves.
float OceanHeight(float x, float z, float t, float H, float L, glm::vec2 wind) {
    if (glm::length(wind) < 1e-4f) wind = {1.0f, 0.0f};
    wind = glm::normalize(wind);
    const float ang[4] = {0.0f, 0.55f, -0.6f, 1.15f}, lf[4] = {1.0f, 0.62f, 0.41f, 0.27f}, af[4] = {0.5f, 0.27f, 0.15f, 0.08f};
    float h = 0.0f;
    for (int i = 0; i < 4; ++i) {
        float c = std::cos(ang[i]), s = std::sin(ang[i]);
        glm::vec2 d(wind.x * c - wind.y * s, wind.x * s + wind.y * c);
        float len = L * lf[i];
        float k = 6.2831853f / len;
        float w = std::sqrt(9.81f * k);
        h += H * af[i] * std::sin(k * (d.x * x + d.y * z) - w * t + i * 1.7f);
    }
    return h;
}

// ============================================================ time of day ====
static glm::vec3 Mix3(const glm::vec3& a, const glm::vec3& b, float t) { return a + (b - a) * glm::clamp(t, 0.0f, 1.0f); }

Environment Scene::EffectiveEnvironment() const {
    Environment e = environment;
    if (e.dayNight) {
        float a = (e.timeOfDay - 6.0f) / 24.0f * 6.2831853f;        // 0 at sunrise, pi/2 at noon
        glm::vec3 S = glm::normalize(glm::vec3(std::cos(a) * 0.86f, std::sin(a), 0.32f + 0.18f * std::cos(a)));
        float h = S.y;
        float day = glm::smoothstep(-0.12f, 0.25f, h);
        float dusk = glm::clamp(1.0f - std::abs(h) / 0.32f, 0.0f, 1.0f) * glm::smoothstep(-0.25f, 0.02f, h);
        e.night = 1.0f - glm::smoothstep(-0.22f, 0.04f, h);
        glm::vec3 nightTop(0.006f, 0.011f, 0.035f), nightHor(0.03f, 0.04f, 0.075f);
        glm::vec3 duskTop(0.28f, 0.33f, 0.52f), duskHor(0.98f, 0.55f, 0.32f);
        glm::vec3 top = Mix3(nightTop, environment.skyTop, day), hor = Mix3(nightHor, environment.skyHorizon, day);
        top = Mix3(top, duskTop, dusk * 0.6f);
        hor = Mix3(hor, duskHor, dusk * 0.85f);
        e.skyTop = top;
        e.skyHorizon = hor;
        e.ambient = Mix3(glm::vec3(0.035f, 0.045f, 0.09f), environment.ambient, day);
        e.ambient = Mix3(e.ambient, glm::vec3(0.45f, 0.32f, 0.28f) * glm::length(environment.ambient), dusk * 0.4f);
        if (h > -0.05f) {   // sun
            e.sunDirection = -S;
            e.sunColor = Mix3(glm::vec3(1.0f, 0.5f, 0.26f), environment.sunColor, glm::smoothstep(0.0f, 0.45f, h));
            e.sunIntensity = environment.sunIntensity * glm::smoothstep(-0.05f, 0.12f, h);
        } else {            // moon (opposite the sun): cold, dim, still casts shadows
            glm::vec3 M = glm::normalize(glm::vec3(-S.x, std::max(-S.y, 0.15f), -S.z));
            e.sunDirection = -M;
            e.sunColor = glm::vec3(0.55f, 0.66f, 1.0f);
            e.sunIntensity = 0.16f * environment.sunIntensity * glm::smoothstep(0.0f, 0.4f, e.night);
        }
        e.fogColor = glm::length(environment.fogColor) > 0.0f ? Mix3(glm::vec3(0.03f, 0.04f, 0.07f), environment.fogColor, day) : glm::vec3(0.0f);
        if (glm::length(e.fogColor) > 0.0f) e.fogColor = Mix3(e.fogColor, duskHor * 0.8f, dusk * 0.5f);
        e.exposure = environment.exposure * (1.0f + e.night * 0.9f);
    }
    // weather (blended values; in the editor they jump straight to the target)
    WeatherState w = m_wx;
    if (!w.init) {
        const float cloudT[6] = {e.cloudCover, 0.82f, 0.95f, 1.0f, 0.7f, 0.9f};
        int wt = glm::clamp(e.weather, 0, 5);
        w.cloud = cloudT[wt];
        w.rain = wt == 2 ? 1.0f : wt == 3 ? 1.5f : 0.0f;
        w.snow = wt == 5 ? 1.0f : 0.0f;
        w.fog = wt == 4 ? 1.0f : 0.0f;
        w.storm = wt == 3 ? 1.0f : 0.0f;
    }
    float overcast = glm::clamp((w.cloud - 0.5f) * 2.0f, 0.0f, 1.0f);
    e.cloudCover = w.cloud;
    e.sunIntensity *= 1.0f - overcast * 0.72f - w.storm * 0.15f;
    float lum = glm::dot(e.ambient, glm::vec3(0.33f));
    e.ambient = Mix3(e.ambient, glm::vec3(lum * 1.15f), overcast * 0.6f);
    e.skyTop = Mix3(e.skyTop, glm::vec3(glm::dot(e.skyTop, glm::vec3(0.3f, 0.5f, 0.2f))) * 0.85f, overcast * 0.75f);
    e.skyHorizon = Mix3(e.skyHorizon, glm::vec3(glm::dot(e.skyHorizon, glm::vec3(0.3f, 0.5f, 0.2f))) * 0.95f, overcast * 0.6f);
    e.fogDensity += w.fog * 0.045f + w.rain * 0.01f + w.snow * 0.012f;
    if (w.fog > 0.0f && e.fogHeightFalloff <= 0.0f) e.fogHeightFalloff = 0.05f;
    if (w.fog + w.rain > 0.0f && glm::length(e.fogColor) > 0.0f) e.fogColor = Mix3(e.fogColor, e.skyHorizon, glm::min(1.0f, w.fog + w.rain * 0.5f));
    e.windStrength *= 1.0f + w.rain * 0.6f + w.storm * 1.4f + w.snow * 0.3f;
    e.wetness = glm::clamp(w.rain * 1.2f, 0.0f, 1.0f);
    e.rain = w.rain;
    e.snow = w.snow;
    e.lightning = w.flash;
    if (w.flash > 0.0f) { e.ambient += glm::vec3(0.6f, 0.65f, 0.8f) * w.flash; e.skyHorizon += glm::vec3(0.5f, 0.55f, 0.7f) * w.flash; }
    e.volumetric = std::max(e.volumetric, w.fog * 0.8f + w.rain * 0.2f);
    if (e.dust > 0.0f) {   // dust / sand storm: brown haze close in
        glm::vec3 sand(0.62f, 0.5f, 0.36f);
        e.fogDensity += e.dust * 0.05f;
        e.fogColor = Mix3(glm::length(e.fogColor) > 0.0f ? e.fogColor : e.skyHorizon, sand * (0.4f + lum), glm::min(1.0f, e.dust * 1.2f));
        e.skyHorizon = Mix3(e.skyHorizon, sand, e.dust * 0.6f);
        e.sunIntensity *= 1.0f - e.dust * 0.5f;
        e.windStrength *= 1.0f + e.dust * 1.5f;
    }
    e.lens = e.lensEffects ? m_wx.lens : glm::vec4(0.0f);
    if (e.clouds == false && w.cloud > 0.6f) e.clouds = true;
    return e;
}

void Scene::UpdateWorld(float dt) {
    Environment& env = environment;
    // time of day
    if (m_running && env.dayNight && env.dayLength > 0.0f) {
        env.timeOfDay += dt * 24.0f / (env.dayLength * 60.0f);
        if (env.timeOfDay >= 24.0f) env.timeOfDay -= 24.0f;
    }
    // weather blends toward its target over a few seconds
    const float cloudT[6] = {env.cloudCover, 0.82f, 0.95f, 1.0f, 0.7f, 0.9f};
    int wt = glm::clamp(env.weather, 0, 5);
    float tc = cloudT[wt], tr = wt == 2 ? 1.0f : wt == 3 ? 1.5f : 0.0f, ts = wt == 5 ? 1.0f : 0.0f;
    float tf = wt == 4 ? 1.0f : 0.0f, tst = wt == 3 ? 1.0f : 0.0f;
    float k = m_wx.init ? std::min(1.0f, dt * 0.3f) : 1.0f;
    m_wx.init = true;
    m_wx.cloud += (tc - m_wx.cloud) * k;
    m_wx.rain += (tr - m_wx.rain) * k;
    m_wx.snow += (ts - m_wx.snow) * k;
    m_wx.fog += (tf - m_wx.fog) * k;
    m_wx.storm += (tst - m_wx.storm) * k;
    // lightning + thunder
    m_wx.flash = std::max(0.0f, m_wx.flash - dt * 4.0f);
    if (m_wx.storm > 0.5f) {
        m_wx.lightningTimer -= dt;
        if (m_wx.lightningTimer <= 0.0f) {
            static uint32_t rng = 12345u;
            rng = noise::Hash(rng);
            m_wx.lightningTimer = 4.0f + noise::Rand01(rng) * 9.0f;
            m_wx.flash = 1.0f;
            m_wx.thunderDelay = 0.4f + noise::Rand01(noise::Hash(rng)) * 2.0f;
        }
    }
    if (m_wx.thunderDelay > 0.0f && (m_wx.thunderDelay -= dt) <= 0.0f) Audio::Play("sounds/thunder.wav", 0.9f);
    // rain / snow particles follow the camera (created on demand, not saved)
    int kind = m_wx.snow > 0.05f ? 2 : m_wx.rain > 0.05f ? 1 : 0;
    if (kind != m_wx.emitterKind) {
        if (m_registry.valid(m_wx.emitter)) m_registry.destroy(m_wx.emitter);
        m_wx.emitter = entt::null;
        m_wx.emitterKind = kind;
        if (kind) {
            Entity fx = CreateEntity("__Weather");
            fx.Get<TagComponent>().tag = "__internal";
            ApplyParticlePreset(fx.Add<ParticleEmitterComponent>(), kind == 1 ? "Rain" : "Snow");
            m_wx.emitter = fx.Handle();
        }
    }
    if (m_registry.valid(m_wx.emitter)) {
        auto& em = m_registry.get<ParticleEmitterComponent>(m_wx.emitter);
        em.rate = kind == 1 ? 900.0f * std::min(m_wx.rain, 1.6f) : 380.0f * m_wx.snow;
    }
    // rain detail around the camera: thin drops in front of it, crowns and droplets where they land
    bool detail = kind == 1 && m_running && m_wx.camValid;
    auto internalFx = [&](entt::entity& h, const char* preset) {
        if (detail && !m_registry.valid(h)) {
            Entity fx = CreateEntity(std::string("__") + preset);
            fx.Get<TagComponent>().tag = "__internal";
            ApplyParticlePreset(fx.Add<ParticleEmitterComponent>(), preset);
            h = fx.Handle();
        } else if (!detail && m_registry.valid(h)) {
            m_registry.destroy(h);
            h = entt::null;
        }
    };
    internalFx(m_wx.nearDrops, "Rain Near");
    internalFx(m_wx.splash, "Rain Splash");
    internalFx(m_wx.bounce, "Rain Bounce");
    if (detail) {
        float r = std::min(m_wx.rain, 1.6f);
        auto& nd = m_registry.get<TransformComponent>(m_wx.nearDrops);
        nd.position = m_wx.camPos + glm::vec3(0.0f, 5.0f, 0.0f);
        m_registry.get<ParticleEmitterComponent>(m_wx.nearDrops).rate = 520.0f * r;
        m_wx.splashAcc += dt * 170.0f * r * Renderer::Settings().particleDensity;
        static uint32_t srng = 777u;
        Entity splash(m_wx.splash, this), bounce(m_wx.bounce, this);
        int guard = 0;
        while (m_wx.splashAcc >= 1.0f && guard++ < 16) {
            m_wx.splashAcc -= 1.0f;
            srng = noise::Hash(srng);
            float a = noise::Rand01(srng) * 6.2832f, d = std::sqrt(noise::Rand01(noise::Hash(srng + 1u))) * 13.0f;
            glm::vec3 p = m_wx.camPos + glm::vec3(std::cos(a) * d, 0.0f, std::sin(a) * d);
            // the drop lands on whatever is highest: a roof, a car, the ground or the water
            RayHit hit;
            float y = -1e9f;
            if (Raycast(glm::vec3(p.x, m_wx.camPos.y + 12.0f, p.z), {0, -1, 0}, 60.0f, hit) && hit.normal.y > 0.3f) y = hit.point.y;
            float g;
            if (TerrainHeight(p.x, p.z, g)) y = std::max(y, g);
            bool water = false;
            if (WaterLevel(p.x, p.z, g) && g > y) { y = g; water = true; }
            if (y < -1e8f) continue;
            p.y = y + 0.02f;
            EmitParticle(splash, p);
            int n = water ? 1 : 3;
            for (int i = 0; i < n; ++i) {
                srng = noise::Hash(srng);
                float b = noise::Rand01(srng) * 6.2832f, sp = 0.4f + noise::Rand01(noise::Hash(srng)) * 0.6f;
                EmitParticle(bounce, p, glm::vec3(std::cos(b) * sp, 1.2f + noise::Rand01(noise::Hash(srng + 7u)) * 1.0f, std::sin(b) * sp));
            }
            if (water) Renderer::AddWaterRipple(p, 0.25f, 0.12f);
        }
    }
    // the camera lens: rain drops gather when it is out in the rain and dry slowly under a roof, frost in the
    // snow, shimmer in hot air, grit in a dust storm; climbing out of water leaves it soaked
    if (m_running && m_wx.camValid) {
        glm::vec4& L = m_wx.lens;
        if ((m_wx.coverTimer -= dt) <= 0.0f) {
            m_wx.coverTimer = 0.35f;
            RayHit hit;
            m_wx.camCovered = Raycast(m_wx.camPos + glm::vec3(0, 0.3f, 0), {0, 1, 0}, 40.0f, hit);
        }
        float level;
        bool under = WaterLevel(m_wx.camPos.x, m_wx.camPos.z, level) && m_wx.camPos.y < level - 0.05f;
        if (m_wx.camUnderwater && !under) L.x = 1.0f;
        m_wx.camUnderwater = under;
        if (under) L.x = 0.0f;
        else if (m_wx.rain > 0.05f && !m_wx.camCovered) L.x = std::min(1.0f, L.x + dt * 0.12f * m_wx.rain);
        else L.x = std::max(0.0f, L.x - dt * 0.05f);
        float frostT = m_wx.camCovered || under ? 0.0f : m_wx.snow * 0.8f;
        L.y += (frostT - L.y) * std::min(1.0f, dt * (frostT > L.y ? 0.08f : 0.25f));
        // heat: hot air in the environment, or standing next to a fire
        float heat = env.heat;
        for (auto [fe, fem, ftf, ftag] : m_registry.view<ParticleEmitterComponent, TransformComponent, TagComponent>().each()) {
            if (!ftag.active || fem.preset != "Fire") continue;
            float fd = glm::length(ftf.position - m_wx.camPos);
            if (fd < 5.0f) heat = std::max(heat, (1.0f - fd / 5.0f) * 0.8f);
        }
        L.z += (heat - L.z) * std::min(1.0f, dt * 1.5f);
        L.w += (env.dust - L.w) * std::min(1.0f, dt * 0.5f);
    } else {
        m_wx.lens = glm::vec4(0.0f);
    }
    // rain sound
    if (m_running) {
        bool want = m_wx.rain > 0.25f;
        if (want && m_wx.rainLoop < 0) m_wx.rainLoop = Audio::PlayLoop("sounds/rain.wav", std::min(1.0f, 0.4f + m_wx.rain * 0.3f), kSoundAmbience);
        if (!want && m_wx.rainLoop >= 0) { Audio::Stop(m_wx.rainLoop); m_wx.rainLoop = -1; }
    }
    UpdateFire(dt);
    UpdateCloth(dt);
}

void Scene::UpdateShapes() {
    for (auto [h, sh] : m_registry.view<ShapeComponent>().each()) {
        if (!sh.dirty) continue;
        sh.dirty = false;
        auto& mr = m_registry.get_or_emplace<MeshRendererComponent>(h);
        mr.mesh = ShapeRegistry::Key(sh.type, sh.params);
    }
}

bool Scene::SculptTerrain(glm::vec2 center, float radius, float strength, int mode, float target) {
    auto v = m_registry.view<TerrainComponent>();
    if (v.begin() == v.end()) return false;
    auto& tc = m_registry.get<TerrainComponent>(*v.begin());
    glm::vec4 r = TerrainSystem::Sculpt(tc, center, radius, strength, mode, target);
    if (m_terrain) {
        m_terrain->Configure(tc);
        m_terrain->Invalidate({r.x, r.y}, {r.z, r.w});
    }
    return true;
}

void Scene::SnapToGround() {
    for (auto [h, gs, tf] : m_registry.view<GroundSnapComponent, TransformComponent>().each()) {
        float g;
        if (!TerrainHeight(tf.position.x, tf.position.z, g)) continue;
        tf.position.y = g + gs.offset;
        if (gs.align) {
            float e = 0.6f, hx0, hx1, hz0, hz1;
            TerrainHeight(tf.position.x - e, tf.position.z, hx0); TerrainHeight(tf.position.x + e, tf.position.z, hx1);
            TerrainHeight(tf.position.x, tf.position.z - e, hz0); TerrainHeight(tf.position.x, tf.position.z + e, hz1);
            tf.rotation.x = glm::degrees(std::atan2(hz0 - hz1, 2 * e));
            tf.rotation.z = glm::degrees(std::atan2(hx1 - hx0, 2 * e));
        }
    }
}

// =================================================================== fire ====
void Scene::Ignite(Entity e) {
    if (!e.Valid()) return;
    auto& f = e.GetOrAdd<FlammableComponent>();
    if (f.burnt || f.burning) return;
    f.burning = true;
    f.heat = f.catchTime;
}
void Scene::Extinguish(Entity e) {
    if (!e.Valid()) return;
    if (auto* f = e.TryGet<FlammableComponent>(); f && f->burning) {
        f->burning = false;
        f->heat = 0.0f;
        SpawnEffect("Smoke", e.Transform().position, 1.0f);
    }
}
bool Scene::IsBurning(Entity e) {
    auto* f = e.Valid() ? e.TryGet<FlammableComponent>() : nullptr;
    return f && f->burning;
}

void Scene::UpdateFire(float dt) {
    if (!m_running) return;
    Environment env = EffectiveEnvironment();
    std::vector<entt::entity> burning;
    for (auto [h, f, tf, tag] : m_registry.view<FlammableComponent, TransformComponent, TagComponent>().each())
        if (f.burning && tag.active) burning.push_back(h);
    // heat sources: burning objects and fire particle emitters (torches, braziers)
    struct Source { glm::vec3 p; float r; entt::entity self; };
    std::vector<Source> sources;
    for (auto h : burning) {
        auto& tf = m_registry.get<TransformComponent>(h);
        auto& f = m_registry.get<FlammableComponent>(h);
        float size = std::max({std::abs(tf.scale.x), std::abs(tf.scale.y), std::abs(tf.scale.z)});
        sources.push_back({tf.position, f.spreadRadius + size * 0.5f, h});
    }
    for (auto [h, em, tf, tag] : m_registry.view<ParticleEmitterComponent, TransformComponent, TagComponent>().each())
        if (tag.active && em.emitting && (em.preset == "Fire" || em.preset == "Big Fire")) sources.push_back({tf.position, 1.2f * std::max(tf.scale.x, 1.0f), h});
    if (!sources.empty()) {
        for (auto [h, f, tf, tag] : m_registry.view<FlammableComponent, TransformComponent, TagComponent>().each()) {
            if (f.burning || f.burnt || !tag.active) continue;
            float best = 0.0f;
            for (auto& s : sources) {
                if (s.self == h) continue;
                float d = glm::distance(s.p, tf.position);
                if (d < s.r) best = std::max(best, 1.0f - d / s.r);
            }
            if (best > 0.0f) f.heat += dt * (0.4f + best) * (1.0f - std::min(env.rain, 1.0f) * 0.7f);
            else f.heat = std::max(0.0f, f.heat - dt * 0.5f);
            if (f.heat >= f.catchTime) { f.burning = true; burning.push_back(h); }
        }
    }
    Entity player = Player();
    for (auto h : burning) {
        if (!m_registry.valid(h)) continue;
        auto& f = m_registry.get<FlammableComponent>(h);
        auto& tf = m_registry.get<TransformComponent>(h);
        auto& st = m_fires[h];
        float size = std::max({std::abs(tf.scale.x), std::abs(tf.scale.y), std::abs(tf.scale.z), 0.5f});
        // flames + smoke + light, one helper entity per fire
        if (!m_registry.valid(st.fx)) {
            Entity fx = CreateEntity("__Fire");
            fx.Get<TagComponent>().tag = "__internal";
            auto& em = fx.Add<ParticleEmitterComponent>();
            ApplyParticlePreset(em, "Big Fire");
            em.spawnBox = glm::vec3(0.45f, 0.2f, 0.45f) * size;
            em.startSize *= std::sqrt(size);
            em.rate *= std::min(3.0f, size);
            auto& l = fx.Add<PointLightComponent>();
            l.color = {1.0f, 0.55f, 0.22f}; l.intensity = 3.0f * std::sqrt(size); l.range = 6.0f + size * 3.0f;
            st.fx = fx.Handle();
            st.strength = 1.0f;
            Entity smoke = SpawnEffect("Smoke", tf.position + glm::vec3(0, size * 0.6f, 0), size);
            smoke.Get<ParticleEmitterComponent>().duration = f.burnTime;
        }
        auto& fxt = m_registry.get<TransformComponent>(st.fx);
        fxt.position = tf.position + glm::vec3(0, std::abs(tf.scale.y) * 0.3f, 0);
        if (auto* l = m_registry.try_get<PointLightComponent>(st.fx)) {
            float t = f.burned * 13.0f;
            l->intensity = 3.0f * std::sqrt(size) * st.strength * (0.8f + 0.2f * std::sin(t) * std::sin(t * 0.37f + 1.0f));
        }
        // rain and water fight it
        float level;
        bool inWater = WaterLevel(tf.position.x, tf.position.z, level) && level > tf.position.y;
        st.strength -= dt * (env.rain * 0.06f + (inWater ? 3.0f : 0.0f));
        st.strength = std::min(1.0f, st.strength + dt * 0.02f);
        if (st.strength <= 0.0f) { Extinguish({h, this}); if (m_registry.valid(st.fx)) m_pendingDestroy.push_back(st.fx); m_fires.erase(h); continue; }
        // hurt things in the flames
        st.dmgTimer -= dt;
        if (st.dmgTimer <= 0.0f) {
            st.dmgTimer = 0.5f;
            float r = size * 0.6f + 0.9f;
            for (auto [o, hp, otf, tag] : m_registry.view<HealthComponent, TransformComponent, TagComponent>().each()) {
                if (o == h || !tag.active) continue;
                if (glm::distance(otf.position + glm::vec3(0, 0.5f, 0), tf.position) < r) Damage({o, this}, f.damage * 0.5f, tf.position);
            }
            (void)player;
        }
        // burn: char the colour, then fall apart
        f.burned += dt;
        if (auto* mr = m_registry.try_get<MeshRendererComponent>(h)) {
            float c = 1.0f - std::min(f.burned / f.burnTime, 1.0f) * 0.8f;
            mr->color = glm::vec4(glm::vec3(mr->color) * std::pow(c, dt * 2.0f), mr->color.a);
        }
        if (f.burned >= f.burnTime) {
            f.burning = false;
            f.burnt = true;
            if (m_registry.valid(st.fx)) m_pendingDestroy.push_back(st.fx);
            m_fires.erase(h);
            Entity e(h, this);
            SpawnEffect("Debris Dust", tf.position, size * 0.5f);
            if (f.destroyWhenBurnt) {
                if (e.Has<DestructibleComponent>()) Break(e, tf.position + glm::vec3(0, 1, 0), 3.0f);
                else DestroyEntity(e);
            }
        }
    }
    for (auto it = m_fires.begin(); it != m_fires.end();) {
        if (!m_registry.valid(it->first)) { if (m_registry.valid(it->second.fx)) m_pendingDestroy.push_back(it->second.fx); it = m_fires.erase(it); }
        else ++it;
    }
}

// ================================================================== cloth ====
struct Scene::ClothState {
    int cols = 0, rows = 0;
    std::vector<glm::vec3> pos, prev, pinLocal;
    std::vector<char> pinned;
    struct Link { int a, b; float rest; };
    std::vector<Link> links;
    std::unique_ptr<Mesh> mesh;
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    float acc = 0.0f, time = 0.0f;
    float w = 0, h = 0;
    int pin = -1;
};

static void BuildCloth(Scene::ClothState& s, const ClothComponent& c, const glm::mat4& world) {
    s.cols = std::max(2, c.columns); s.rows = std::max(2, c.rows);
    s.w = c.width; s.h = c.height; s.pin = c.pin;
    int n = s.cols * s.rows;
    s.pos.assign(n, glm::vec3(0)); s.prev.assign(n, glm::vec3(0)); s.pinLocal.assign(n, glm::vec3(0)); s.pinned.assign(n, 0);
    for (int y = 0; y < s.rows; ++y)
        for (int x = 0; x < s.cols; ++x) {
            int i = y * s.cols + x;
            glm::vec3 local((x / float(s.cols - 1) - 0.5f) * c.width, -y / float(s.rows - 1) * c.height, 0.0f);
            if (c.pin == 2) local = glm::vec3(x / float(s.cols - 1) * c.width, -y / float(s.rows - 1) * c.height + c.height * 0.5f, 0.0f);
            if (c.pin == 3) local = glm::vec3((x / float(s.cols - 1) - 0.5f) * c.width, 0.0f, (y / float(s.rows - 1) - 0.5f) * c.height);
            s.pinLocal[i] = local;
            s.pos[i] = s.prev[i] = glm::vec3(world * glm::vec4(local, 1.0f));
            bool pin = (c.pin == 0 && y == 0) || (c.pin == 1 && y == 0 && (x == 0 || x == s.cols - 1)) || (c.pin == 2 && x == 0) ||
                       (c.pin == 3 && (x == 0 || x == s.cols - 1) && (y == 0 || y == s.rows - 1));
            s.pinned[i] = pin ? 1 : 0;
        }
    s.links.clear();
    auto link = [&](int a, int b) { s.links.push_back({a, b, glm::distance(s.pos[a], s.pos[b])}); };
    for (int y = 0; y < s.rows; ++y)
        for (int x = 0; x < s.cols; ++x) {
            int i = y * s.cols + x;
            if (x + 1 < s.cols) link(i, i + 1);
            if (y + 1 < s.rows) link(i, i + s.cols);
            if (x + 1 < s.cols && y + 1 < s.rows) { link(i, i + s.cols + 1); link(i + 1, i + s.cols); }
            if (x + 2 < s.cols) link(i, i + 2);
            if (y + 2 < s.rows) link(i, i + 2 * s.cols);
        }
    s.idx.clear();
    for (int y = 0; y + 1 < s.rows; ++y)
        for (int x = 0; x + 1 < s.cols; ++x) {
            uint32_t a = y * s.cols + x, b = a + 1, c2 = a + s.cols, d = c2 + 1;
            s.idx.insert(s.idx.end(), {a, c2, b, b, c2, d});
        }
    s.verts.assign(n, Vertex{});
    for (int y = 0; y < s.rows; ++y)
        for (int x = 0; x < s.cols; ++x) s.verts[y * s.cols + x].uv = {x / float(s.cols - 1), y / float(s.rows - 1)};
    s.mesh.reset();
}

void Scene::UpdateCloth(float dt) {
    Environment env = EffectiveEnvironment();
    glm::vec2 wd = glm::length(env.windDirection) > 1e-4f ? glm::normalize(env.windDirection) : glm::vec2(1, 0);
    Entity player = Player();
    glm::vec3 pp = player ? player.Transform().position : glm::vec3(1e9f);
    for (auto [h, c, tf, tag] : m_registry.view<ClothComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        auto& sp = m_cloth[h];
        if (!sp) sp = std::make_shared<ClothState>();
        auto& s = *sp;
        glm::mat4 world = tf.Matrix();
        if (s.cols != std::max(2, c.columns) || s.rows != std::max(2, c.rows) || s.w != c.width || s.h != c.height || s.pin != c.pin)
            BuildCloth(s, c, world);
        s.acc += std::min(dt, 0.1f);
        const float step = 1.0f / 60.0f;
        int steps = 0;
        while (s.acc >= step && steps < 3) {
            s.acc -= step; ++steps;
            s.time += step;
            float gust = 0.55f + 0.45f * std::sin(s.time * 1.3f) * std::sin(s.time * 0.47f + 2.0f);
            glm::vec3 wind = glm::vec3(wd.x, 0.0f, wd.y) * env.windStrength * c.wind * 6.0f * gust;
            // forces per triangle along its normal (makes flags ripple)
            std::vector<glm::vec3> force(s.pos.size(), glm::vec3(0, -9.81f * c.gravity, 0));
            for (size_t t = 0; t + 2 < s.idx.size(); t += 3) {
                int a = s.idx[t], b = s.idx[t + 1], d = s.idx[t + 2];
                glm::vec3 n = glm::cross(s.pos[b] - s.pos[a], s.pos[d] - s.pos[a]);
                float len = glm::length(n);
                if (len < 1e-6f) continue;
                n /= len;
                float noise = 0.75f + 0.25f * std::sin(s.time * 5.0f + s.pos[a].x * 0.8f + s.pos[a].y * 1.3f);
                glm::vec3 f = n * glm::dot(n, wind) * noise;
                force[a] += f; force[b] += f; force[d] += f;
            }
            for (size_t i = 0; i < s.pos.size(); ++i) {
                if (s.pinned[i]) { s.prev[i] = s.pos[i]; s.pos[i] = glm::vec3(world * glm::vec4(s.pinLocal[i], 1.0f)); continue; }
                glm::vec3 v = (s.pos[i] - s.prev[i]) * 0.985f;
                s.prev[i] = s.pos[i];
                s.pos[i] += v + force[i] * step * step;
            }
            float stiff = glm::clamp(c.stiffness, 0.05f, 1.0f);
            for (int it = 0; it < 6; ++it) {
                for (auto& l : s.links) {
                    glm::vec3 d = s.pos[l.b] - s.pos[l.a];
                    float len = glm::length(d);
                    if (len < 1e-6f) continue;
                    glm::vec3 corr = d * ((len - l.rest) / len) * 0.5f * stiff;
                    bool pa = s.pinned[l.a], pb = s.pinned[l.b];
                    if (!pa && !pb) { s.pos[l.a] += corr; s.pos[l.b] -= corr; }
                    else if (!pa) s.pos[l.a] += corr * 2.0f;
                    else if (!pb) s.pos[l.b] -= corr * 2.0f;
                }
            }
            // collisions: the player (capsule as two spheres) and the ground
            for (size_t i = 0; i < s.pos.size(); ++i) {
                if (s.pinned[i]) continue;
                if (c.collidePlayer && player) {
                    for (float hy : {0.5f, 1.2f}) {
                        glm::vec3 cc = pp + glm::vec3(0, hy, 0);
                        glm::vec3 d = s.pos[i] - cc;
                        float dl = glm::length(d);
                        if (dl < 0.45f && dl > 1e-5f) s.pos[i] = cc + d / dl * 0.45f;
                    }
                }
                float g;
                if (TerrainHeight(s.pos[i].x, s.pos[i].z, g) && s.pos[i].y < g + 0.02f) s.pos[i].y = g + 0.02f;
            }
        }
    }
    for (auto it = m_cloth.begin(); it != m_cloth.end();)
        if (!m_registry.valid(it->first) || !m_registry.all_of<ClothComponent>(it->first)) it = m_cloth.erase(it); else ++it;
}

// =================================================================== hair ====
struct Scene::HairState {
    struct Strand { std::vector<glm::vec3> rest, p, prev; std::vector<float> pull; float seg = 0.04f; };
    std::vector<Strand> strands;
    std::unique_ptr<Mesh> mesh;
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    int style = -1, count = 0;
    float length = 0.0f, radius = 0.0f, stiffness = -1.0f;
    bool placed = false;
};

// Hair is laid out in a head frame where +Y is up, -Z is the face and +Z the back of the head. Each
// strand has a styled rest shape (combed along the scalp, then hanging); the simulation keeps the roots
// on that shape and lets the rest swing with gravity, wind and motion, colliding with head and shoulders.
static void BuildHair(Scene::HairState& s, const HairComponent& hc) {
    s.strands.clear();
    s.style = hc.style; s.count = hc.strands; s.length = hc.length; s.radius = hc.radius; s.stiffness = hc.stiffness;
    s.placed = false;
    uint32_t rng = 977u;
    auto rnd = [&]() { rng = noise::Hash(rng + 1u); return noise::Rand01(rng); };
    const float r = hc.radius;
    const int segs = hc.style == 1 || hc.style == 2 ? 8 : 5;
    float stiff = glm::clamp(hc.stiffness, 0.0f, 1.0f);
    glm::vec3 tie(0.0f, 0.15f * r, 1.08f * r);                    // ponytail knot at the back of the head
    for (int k = 0; k < std::max(4, hc.strands); ++k) {
        glm::vec3 n;
        int tries = 0;
        do {   // root on the scalp: upper sphere, face and ears left clear
            float z = rnd() * 2.0f - 1.0f, a = rnd() * 6.2831f, q = std::sqrt(std::max(0.0f, 1.0f - z * z));
            n = glm::vec3(std::cos(a) * q, std::abs(z) * 0.95f + 0.05f, std::sin(a) * q);
            n = glm::normalize(n);
        } while (++tries < 20 && ((n.z < -0.25f && n.y < 0.72f) || n.y < 0.12f || (hc.style == 3 && std::abs(n.x) > 0.16f)));
        float len = hc.length * (0.8f + rnd() * 0.4f);
        if (hc.style == 1) len *= 2.4f;
        Scene::HairState::Strand st;
        glm::vec3 root = n * r;
        float toTie = glm::length(tie - root);
        if (hc.style == 2) len = toTie + hc.length * 1.8f;   // reach the knot, then the tail
        st.seg = len / segs;
        st.rest.resize(segs + 1);
        st.pull.resize(segs + 1);
        st.rest[0] = root;
        glm::vec3 pos = root;
        int tied = 0;   // ponytail: segments up to the knot
        bool hanging = false;
        for (int i = 1; i <= segs; ++i) {
            glm::vec3 nn = glm::normalize(pos);
            glm::vec3 dir;
            if (hc.style == 3) dir = glm::normalize(nn + glm::vec3(0, 0.35f, 0.2f));          // mohawk: stands up
            else if (hc.style == 2 && glm::length(tie - pos) > st.seg * 0.6f) {               // ponytail: combed to the knot
                dir = glm::normalize(tie - pos);
                tied = i;
            } else {
                // comb back over the top (front roots) or down the back / sides, then hang once behind
                glm::vec3 want = nn.z < -0.05f ? glm::vec3(0.0f, -0.4f, 1.0f) : glm::vec3(0.0f, -1.0f, 0.35f);
                glm::vec3 comb = want - nn * glm::dot(want, nn);
                if (glm::length(comb) < 1e-3f) comb = glm::vec3(0, 0, 1);
                comb = glm::normalize(comb);
                if (hc.style == 2 || (hc.style == 1 && (nn.z > -0.05f || std::abs(nn.x) > 0.55f) && nn.y < 0.75f)) hanging = true;
                dir = hanging ? glm::normalize(glm::mix(comb, glm::vec3(0, -1, 0.1f), 0.75f)) : comb;
            }
            pos += dir * st.seg;
            if (hc.style != 3 && !hanging) {   // stay on (just above) the scalp
                float l = glm::length(pos);
                if (l < r * 1.04f) pos = pos / std::max(l, 1e-5f) * r * 1.04f;
            }
            st.rest[i] = pos;
        }
        for (int i = 0; i <= segs; ++i) {
            float t = (float)i / segs;
            switch (hc.style) {
                case 0: st.pull[i] = 0.25f + 0.45f * stiff; break;                                  // short: keeps its shape
                case 3: st.pull[i] = 0.35f + 0.5f * stiff; break;                                   // mohawk: stiff
                case 2: st.pull[i] = i <= tied ? 0.8f : 0.015f * stiff; break;                     // ponytail swings freely
                default: st.pull[i] = (0.05f + 0.55f * stiff) * std::pow(1.0f - t, 3.0f); break;    // long: only the roots hold
            }
        }
        st.p = st.rest;
        st.prev = st.rest;
        s.strands.push_back(st);
    }
    s.mesh.reset();
}

static void SimulateHair(Scene& scene, Scene::HairState& s, const HairComponent& hc, const glm::vec3& center, const glm::mat3& R, float dt,
                         const Environment& env) {
    glm::vec2 wd = glm::length(env.windDirection) > 1e-4f ? glm::normalize(env.windDirection) : glm::vec2(1, 0);
    static float time = 0.0f;
    time += dt;
    glm::vec3 wind = glm::vec3(wd.x, 0, wd.y) * env.windStrength * (0.6f + 0.4f * std::sin(time * 2.3f)) * 1.2f;
    float k = std::min(1.0f, dt * 60.0f);   // frame-rate independent pull
    const float r = hc.radius;
    // collision spheres in the head frame: head, neck / upper back, torso
    const glm::vec3 sc[3] = {glm::vec3(0.0f), glm::vec3(0.0f, -0.24f, 0.03f), glm::vec3(0.0f, -0.52f, 0.02f)};
    const float sr[3] = {r * 1.03f, 0.1f, 0.24f};
    glm::vec3 wsc[3];
    for (int c = 0; c < 3; ++c) wsc[c] = center + R * sc[c];
    for (auto& st : s.strands) {
        size_t n = st.p.size();
        if (!s.placed) for (size_t i = 0; i < n; ++i) st.p[i] = st.prev[i] = center + R * st.rest[i];
        st.p[0] = st.prev[0] = center + R * st.rest[0];
        for (size_t i = 1; i < n; ++i) {
            glm::vec3 v = (st.p[i] - st.prev[i]) * 0.9f;
            st.prev[i] = st.p[i];
            st.p[i] += v + (glm::vec3(0, -9.81f, 0) + wind) * dt * dt;
            glm::vec3 rest = center + R * st.rest[i];
            st.p[i] += (rest - st.p[i]) * std::min(1.0f, st.pull[i] * k);
        }
        for (int it = 0; it < 3; ++it)
            for (size_t i = 1; i < n; ++i) {
                glm::vec3 d = st.p[i] - st.p[i - 1];
                float l = glm::length(d);
                if (l > 1e-6f) st.p[i] = st.p[i - 1] + d / l * st.seg;
                for (int c = 0; c < 3; ++c) {
                    glm::vec3 fc = st.p[i] - wsc[c];
                    float dc = glm::length(fc);
                    if (dc < sr[c] && dc > 1e-5f) st.p[i] = wsc[c] + fc / dc * sr[c];
                }
            }
    }
    s.placed = true;
    (void)scene;
}

// ============================================================ submission ====
void Scene::SubmitWorld(const RenderCamera& camera) {
    if (!GpuReady()) return;
    // cloth
    for (auto& [h, sp] : m_cloth) {
        if (!m_registry.valid(h) || !m_registry.get<TagComponent>(h).active) continue;
        auto& c = m_registry.get<ClothComponent>(h);
        auto& s = *sp;
        if (s.pos.empty()) continue;
        for (int y = 0; y < s.rows; ++y)
            for (int x = 0; x < s.cols; ++x) {
                int i = y * s.cols + x;
                glm::vec3 dx = s.pos[y * s.cols + std::min(x + 1, s.cols - 1)] - s.pos[y * s.cols + std::max(x - 1, 0)];
                glm::vec3 dy = s.pos[std::min(y + 1, s.rows - 1) * s.cols + x] - s.pos[std::max(y - 1, 0) * s.cols + x];
                glm::vec3 n = glm::cross(dy, dx);
                float l = glm::length(n);
                s.verts[i].position = s.pos[i];
                s.verts[i].normal = l > 1e-6f ? n / l : glm::vec3(0, 0, 1);
            }
        if (!s.mesh) s.mesh = std::make_unique<Mesh>(s.verts, s.idx);
        else s.mesh->UpdateVertices(s.verts);
        Material m;
        m.color = c.color;
        if (!c.texture.empty()) m.albedo = Assets::GetTexture(c.texture).get();
        m.doubleSided = true;
        m.roughness = 0.85f;
        m.translucency = 0.35f;
        Renderer::SubmitMesh(s.mesh.get(), glm::mat4(1.0f), m, true);
    }
    // hair
    float dt = 1.0f / 60.0f;
    static float lastT = Renderer::Time();
    float now = Renderer::Time();
    dt = glm::clamp(now - lastT, 0.0f, 0.05f);
    lastT = now;
    Environment env = EffectiveEnvironment();
    for (auto [h, hc, tf, tag] : m_registry.view<HairComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        auto& sp = m_hair[h];
        if (!sp) sp = std::make_shared<HairState>();
        auto& s = *sp;
        if (s.style != hc.style || s.count != hc.strands || s.length != hc.length || s.radius != hc.radius || s.stiffness != hc.stiffness)
            BuildHair(s, hc);
        // head position from the animated bone, orientation from the character (+Y up, -Z face)
        glm::mat4 head;
        if (!BoneWorld({h, this}, hc.bone, head)) head = tf.Matrix() * glm::translate(glm::mat4(1.0f), glm::vec3(0, 1.6f, 0));
        glm::mat3 R = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(tf.rotation.y), glm::vec3(0, 1, 0)));
        glm::vec3 center = glm::vec3(head[3]) + glm::vec3(0.0f, hc.offset.y, 0.0f) + R * glm::vec3(hc.offset.x, 0.0f, hc.offset.z);
        SimulateHair(*this, s, hc, center, R, std::max(dt, 1e-4f), env);
        size_t per = s.strands.empty() ? 0 : s.strands[0].p.size();
        size_t nv = s.strands.size() * per * 2;
        s.verts.resize(nv);
        if (s.idx.empty() || s.idx.size() != s.strands.size() * (per - 1) * 6) {
            s.idx.clear();
            for (size_t k = 0; k < s.strands.size(); ++k)
                for (size_t i = 0; i + 1 < per; ++i) {
                    uint32_t a = (uint32_t)((k * per + i) * 2);
                    s.idx.insert(s.idx.end(), {a, a + 2, a + 1, a + 1, a + 2, a + 3});
                }
            s.mesh.reset();
        }
        for (size_t k = 0; k < s.strands.size(); ++k) {
            auto& st = s.strands[k];
            for (size_t i = 0; i < per; ++i) {
                glm::vec3 t = i + 1 < per ? st.p[i + 1] - st.p[i] : st.p[i] - st.p[i - 1];
                glm::vec3 toCam = camera.position - st.p[i];
                glm::vec3 side = glm::cross(t, toCam);
                float sl = glm::length(side);
                side = sl > 1e-6f ? side / sl : glm::vec3(1, 0, 0);
                float w = hc.width * (1.0f - 0.7f * (float)i / per);
                glm::vec3 n = glm::normalize(glm::cross(side, t) + glm::vec3(1e-5f));
                Vertex& v0 = s.verts[(k * per + i) * 2];
                Vertex& v1 = s.verts[(k * per + i) * 2 + 1];
                v0.position = st.p[i] - side * w; v1.position = st.p[i] + side * w;
                v0.normal = v1.normal = n;
                v0.uv = {0.0f, (float)i / per}; v1.uv = {1.0f, (float)i / per};
            }
        }
        if (s.verts.empty()) continue;
        if (!s.mesh) s.mesh = std::make_unique<Mesh>(s.verts, s.idx);
        else s.mesh->UpdateVertices(s.verts);
        Material m;
        m.color = glm::vec4(hc.color, 1.0f);
        m.doubleSided = true;
        m.roughness = 0.72f;
        m.translucency = 0.08f;
        Renderer::SubmitMesh(s.mesh.get(), glm::mat4(1.0f), m, true);
    }
    for (auto it = m_hair.begin(); it != m_hair.end();)
        if (!m_registry.valid(it->first) || !m_registry.all_of<HairComponent>(it->first)) it = m_hair.erase(it); else ++it;
}

} // namespace ember
