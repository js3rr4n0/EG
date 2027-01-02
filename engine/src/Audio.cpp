#include "ember/Audio.h"
#include "ember/Core.h"

// Ogg Vorbis through stb_vorbis (the implementation is included at the end of this file)
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include <miniaudio.h>

#include <algorithm>
#include <list>
#include <memory>
#include <unordered_map>

namespace ember {

static ma_engine* g_engine = nullptr;
static ma_sound_group g_groups[3];
static bool g_groupsReady = false;
static std::unordered_map<int, std::unique_ptr<ma_sound>> g_loops;
static int g_nextHandle = 1;
static std::list<std::unique_ptr<ma_sound>> g_oneShots;   // and loops that are fading out
static std::unique_ptr<ma_sound> g_music;
static std::string g_musicClip;

static ma_sound_group* Group(int g) { return g_groupsReady ? &g_groups[std::clamp(g, 0, 2)] : nullptr; }

bool Audio::Init() {
    g_engine = new ma_engine();
    if (ma_engine_init(nullptr, g_engine) != MA_SUCCESS) {
        EMBER_WARN("Audio device unavailable - sound disabled");
        delete g_engine;
        g_engine = nullptr;
        return false;
    }
    g_groupsReady = true;
    for (auto& g : g_groups)
        if (ma_sound_group_init(g_engine, 0, nullptr, &g) != MA_SUCCESS) g_groupsReady = false;
    return true;
}

void Audio::Suspend(bool on) {
    if (g_engine) on ? ma_engine_stop(g_engine) : ma_engine_start(g_engine);
}

void Audio::Shutdown() {
    StopAll();
    if (g_music) { ma_sound_uninit(g_music.get()); g_music.reset(); }
    if (g_engine) {
        if (g_groupsReady) for (auto& g : g_groups) ma_sound_group_uninit(&g);
        g_groupsReady = false;
        ma_engine_uninit(g_engine);
        delete g_engine;
        g_engine = nullptr;
    }
}

void Audio::Update() {
    for (auto it = g_oneShots.begin(); it != g_oneShots.end();) {
        if (ma_sound_at_end(it->get()) || !ma_sound_is_playing(it->get())) { ma_sound_uninit(it->get()); it = g_oneShots.erase(it); }
        else ++it;
    }
}

static ma_sound* NewSound(const std::string& clip, bool stream, bool spatial, int group) {
    if (!g_engine || clip.empty()) return nullptr;
    auto s = std::make_unique<ma_sound>();
    ma_uint32 flags = stream ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE;   // DECODE: decoded once, shared through the cache
    if (!spatial) flags |= MA_SOUND_FLAG_NO_SPATIALIZATION;
    if (ma_sound_init_from_file(g_engine, AssetPath(clip).c_str(), flags, Group(group), nullptr, s.get()) != MA_SUCCESS) {
        EMBER_WARN("Could not open audio '%s'", clip.c_str());
        return nullptr;
    }
    return s.release();
}

static void Place(ma_sound* s, const glm::vec3& p, float range) {
    ma_sound_set_position(s, p.x, p.y, p.z);
    ma_sound_set_attenuation_model(s, ma_attenuation_model_linear);
    ma_sound_set_min_distance(s, std::max(0.5f, range * 0.12f));
    ma_sound_set_max_distance(s, std::max(1.0f, range));
    ma_sound_set_rolloff(s, 1.0f);
}

static void Fire(ma_sound* s, float volume, float pitch) {
    ma_sound_set_volume(s, volume);
    ma_sound_set_pitch(s, std::clamp(pitch, 0.25f, 4.0f));
    ma_sound_start(s);
    g_oneShots.emplace_back(s);
}

void Audio::Play(const std::string& clip, float volume, float pitch) {
    Update();
    if (g_oneShots.size() >= 48) return;   // cap simultaneous voices
    if (ma_sound* s = NewSound(clip, false, false, kSoundEffects)) Fire(s, volume, pitch);
}

void Audio::PlayAt(const std::string& clip, const glm::vec3& position, float volume, float range, float pitch, int group) {
    Update();
    if (g_oneShots.size() >= 48 || !g_engine) return;
    ma_vec3f l = ma_engine_listener_get_position(g_engine, 0);
    if (glm::distance(glm::vec3(l.x, l.y, l.z), position) > range * 1.05f) return;   // too far to hear
    if (ma_sound* s = NewSound(clip, false, true, group)) { Place(s, position, range); Fire(s, volume, pitch); }
}

static int Keep(ma_sound* s, float volume) {
    ma_sound_set_looping(s, MA_TRUE);
    ma_sound_set_volume(s, volume);
    ma_sound_start(s);
    int h = g_nextHandle++;
    g_loops[h].reset(s);
    return h;
}

int Audio::PlayLoop(const std::string& clip, float volume, int group) {
    ma_sound* s = NewSound(clip, true, false, group);
    return s ? Keep(s, volume) : 0;
}

int Audio::PlayLoopAt(const std::string& clip, const glm::vec3& position, float volume, float range, int group) {
    ma_sound* s = NewSound(clip, true, true, group);
    if (!s) return 0;
    Place(s, position, range);
    return Keep(s, volume);
}

void Audio::SetLoopPosition(int handle, const glm::vec3& p) {
    auto it = g_loops.find(handle);
    if (it != g_loops.end()) ma_sound_set_position(it->second.get(), p.x, p.y, p.z);
}

void Audio::SetLoopVolume(int handle, float v) {
    auto it = g_loops.find(handle);
    if (it != g_loops.end()) ma_sound_set_volume(it->second.get(), v);
}

void Audio::Stop(int handle, float fade) {
    auto it = g_loops.find(handle);
    if (it == g_loops.end()) return;
    if (fade > 0.0f) {
        ma_sound_stop_with_fade_in_milliseconds(it->second.get(), (ma_uint64)(fade * 1000.0f));
        g_oneShots.push_back(std::move(it->second));   // freed once silent
    } else ma_sound_uninit(it->second.get());
    g_loops.erase(it);
}

void Audio::StopAll() {
    for (auto& [h, s] : g_loops) ma_sound_uninit(s.get());
    g_loops.clear();
    for (auto& s : g_oneShots) ma_sound_uninit(s.get());
    g_oneShots.clear();
    if (g_music) { ma_sound_uninit(g_music.get()); g_music.reset(); }
    g_musicClip.clear();
}

void Audio::PlayMusic(const std::string& clip, float volume, float fade) {
    if (!g_engine) return;
    if (clip == g_musicClip && g_music) { ma_sound_set_volume(g_music.get(), volume); return; }
    ma_uint64 ms = (ma_uint64)(std::max(0.0f, fade) * 1000.0f);
    if (g_music) {
        if (ms > 0) { ma_sound_stop_with_fade_in_milliseconds(g_music.get(), ms); g_oneShots.push_back(std::move(g_music)); }
        else { ma_sound_uninit(g_music.get()); g_music.reset(); }
    }
    g_musicClip = clip;
    if (clip.empty()) return;
    ma_sound* s = NewSound(clip, true, false, kSoundMusic);
    if (!s) { g_musicClip.clear(); return; }
    g_music.reset(s);
    ma_sound_set_looping(s, MA_TRUE);
    ma_sound_set_volume(s, volume);
    if (ms > 0) ma_sound_set_fade_in_milliseconds(s, 0.0f, volume, ms);
    ma_sound_start(s);
}

const std::string& Audio::Music() { return g_musicClip; }

void Audio::SetListener(const glm::vec3& p, const glm::vec3& f) {
    if (!g_engine) return;
    ma_engine_listener_set_position(g_engine, 0, p.x, p.y, p.z);
    glm::vec3 d = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec3(0, 0, -1);
    ma_engine_listener_set_direction(g_engine, 0, d.x, d.y, d.z);
    ma_engine_listener_set_world_up(g_engine, 0, 0, 1, 0);
}

void Audio::SetMasterVolume(float v) { if (g_engine) ma_engine_set_volume(g_engine, std::max(0.0f, v)); }
void Audio::SetGroupVolume(int group, float v) { if (ma_sound_group* g = Group(group)) ma_sound_group_set_volume(g, std::max(0.0f, v)); }
bool Audio::Available() { return g_engine != nullptr; }

} // namespace ember

#undef STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
