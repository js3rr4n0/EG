// Sound in the level (4.0): sound sources (loops, 3D, random repeats), the level's music (day / night) and footsteps
// that change with the ground under the feet.
#include "ember/Audio.h"
#include "ember/Core.h"
#include "ember/Renderer.h"
#include "ember/Scene.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace ember {

namespace {
std::mt19937& Rng() { static std::mt19937 r(1234567u); return r; }
float Rand(float a, float b) { return a + (b - a) * std::uniform_real_distribution<float>(0.0f, 1.0f)(Rng()); }

// "a.ogg; b.ogg; c.ogg" -> one of them
std::string PickClip(const std::string& list) {
    if (list.find(';') == std::string::npos) return list;
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= list.size()) {
        size_t b = list.find(';', a);
        if (b == std::string::npos) b = list.size();
        std::string s = list.substr(a, b - a);
        while (!s.empty() && s.front() == ' ') s.erase(s.begin());
        while (!s.empty() && s.back() == ' ') s.pop_back();
        if (!s.empty()) out.push_back(s);
        a = b + 1;
    }
    if (out.empty()) return "";
    return out[std::uniform_int_distribution<size_t>(0, out.size() - 1)(Rng())];
}
}   // namespace

std::string Scene::SurfaceUnder(const glm::vec3& feet, Entity ignore) {
    float w;
    if (WaterLevel(feet.x, feet.z, w) && w > feet.y + 0.05f) return "Water";
    RayHit hit;
    if (Raycast(feet + glm::vec3(0, 0.4f, 0), {0, -1, 0}, 1.2f, hit, ignore) && hit.entity.Valid()) {
        if (auto* mr = hit.entity.TryGet<MeshRendererComponent>(); mr && !mr->surface.empty()) return mr->surface;
        if (hit.entity.Has<TerrainComponent>()) return "Grass";
        return "";
    }
    float g;
    if (TerrainHeight(feet.x, feet.z, g) && std::abs(g - feet.y) < 0.6f) return "Grass";
    return "";
}

void Scene::UpdateSounds(float dt) {
    const auto& set = Renderer::Settings();
    Audio::SetMasterVolume(set.masterVolume);
    Audio::SetGroupVolume(kSoundEffects, set.effectsVolume);
    Audio::SetGroupVolume(kSoundMusic, set.musicVolume);
    Audio::SetGroupVolume(kSoundAmbience, set.ambienceVolume);
    Audio::Update();
    // the level's music, the night one after dark
    std::string want = sound.music;
    if (!sound.nightMusic.empty() && environment.night > 0.5f) want = sound.nightMusic;
    if (want != m_musicNow) {
        m_musicNow = want;
        Audio::PlayMusic(want, sound.musicVolume, 3.0f);
    }
    // sound sources
    for (auto [h, a, tf, tag] : m_registry.view<AudioSourceComponent, TransformComponent, TagComponent>().each()) {
        if (a.clip.empty()) continue;
        if (!tag.active) {
            if (a.handle) { Audio::Stop(a.handle, 0.5f); a.handle = 0; }
            continue;
        }
        if (a.loop) {
            if (!a.handle && a.timer >= 0.0f) {
                std::string clip = PickClip(a.clip);
                a.handle = a.spatial ? Audio::PlayLoopAt(clip, tf.position, a.volume, a.range, a.group) : Audio::PlayLoop(clip, a.volume, a.group);
                if (!a.handle) a.timer = -1.0f;   // missing file: don't try every frame
            }
            if (a.handle && a.spatial) Audio::SetLoopPosition(a.handle, tf.position);
            continue;
        }
        if (a.timer < 0.0f) continue;   // waits for a rule or a script
        a.timer -= dt;
        if (a.timer > 0.0f) continue;
        std::string clip = PickClip(a.clip);
        float pitch = 1.0f + (a.pitchVariation > 0.0f ? Rand(-a.pitchVariation, a.pitchVariation) : 0.0f);
        if (a.spatial) Audio::PlayAt(clip, tf.position, a.volume, a.range, pitch, a.group);
        else Audio::Play(clip, a.volume, pitch);
        a.timer = a.repeatMax > 0.0f ? Rand(std::min(a.repeatMin, a.repeatMax), std::max(a.repeatMin, a.repeatMax)) : -1.0f;
    }
    // footsteps
    if (sound.steps.empty()) return;
    Entity player = Player();
    for (auto [h, an, tf, tag] : m_registry.view<AnimatorComponent, TransformComponent, TagComponent>().each()) {
        if (!tag.active) continue;
        bool isPlayer = player && player.Handle() == h;
        if (!isPlayer && !sound.everyoneSteps) continue;
        if (auto* hc = m_registry.try_get<HealthComponent>(h); hc && hc->hp <= 0.0f) continue;
        glm::vec4& st = m_steps[h];
        glm::vec3 last(st);
        if (st.w < 0.0f || glm::distance(last, tf.position) > 3.0f) { st = glm::vec4(tf.position, 0.0f); continue; }   // teleported
        float flat = glm::length(glm::vec2(tf.position.x - last.x, tf.position.z - last.z));
        bool grounded = std::abs(tf.position.y - last.y) < 0.12f;
        float speed = flat / std::max(dt, 1e-4f);
        st = glm::vec4(tf.position, st.w + (grounded ? flat : 0.0f));
        float stride = std::clamp(0.45f + speed * 0.11f, 0.6f, 1.4f);
        if (st.w < stride || speed < 0.4f) continue;
        st.w = 0.0f;
        std::string surface = SurfaceUnder(tf.position, Entity(h, this));
        std::string list;
        for (auto& [s, files] : sound.steps) if (s == surface) list = files;
        if (list.empty()) for (auto& [s, files] : sound.steps) if (s.empty()) list = files;
        if (list.empty()) continue;
        float vol = sound.stepVolume * std::clamp(0.6f + speed * 0.08f, 0.6f, 1.2f);
        Audio::PlayAt(PickClip(list), tf.position, isPlayer ? vol : vol * 0.8f, isPlayer ? 40.0f : 16.0f, Rand(0.92f, 1.08f));
    }
}

}   // namespace ember
