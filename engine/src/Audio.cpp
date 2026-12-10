#include "ember/Audio.h"
#include "ember/Core.h"

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include <miniaudio.h>

#include <memory>
#include <unordered_map>
#include <list>

namespace ember {

static ma_engine* g_engine = nullptr;
static std::unordered_map<int, std::unique_ptr<ma_sound>> g_loops;
static int g_nextHandle = 1;
static std::list<std::unique_ptr<ma_sound>> g_oneShots;

bool Audio::Init() {
    g_engine = new ma_engine();
    if (ma_engine_init(nullptr, g_engine) != MA_SUCCESS) {
        EMBER_WARN("Audio device unavailable - sound disabled");
        delete g_engine;
        g_engine = nullptr;
        return false;
    }
    return true;
}

void Audio::Shutdown() {
    StopAll();
    if (g_engine) { ma_engine_uninit(g_engine); delete g_engine; g_engine = nullptr; }
}

void Audio::Play(const std::string& clip, float volume) {
    if (!g_engine || clip.empty()) return;
    // Recycle finished one-shots so memory stays flat.
    for (auto it = g_oneShots.begin(); it != g_oneShots.end();) {
        if (ma_sound_at_end(it->get())) { ma_sound_uninit(it->get()); it = g_oneShots.erase(it); }
        else ++it;
    }
    if (g_oneShots.size() >= 32) return;   // cap simultaneous voices
    auto s = std::make_unique<ma_sound>();
    // DECODE: decoded once and shared through miniaudio's resource manager cache.
    if (ma_sound_init_from_file(g_engine, AssetPath(clip).c_str(), MA_SOUND_FLAG_DECODE, nullptr, nullptr, s.get()) != MA_SUCCESS) {
        EMBER_WARN("Could not open audio '%s'", clip.c_str());
        return;
    }
    ma_sound_set_volume(s.get(), volume);
    ma_sound_start(s.get());
    g_oneShots.push_back(std::move(s));
}

int Audio::PlayLoop(const std::string& clip, float volume) {
    if (!g_engine || clip.empty()) return 0;
    auto s = std::make_unique<ma_sound>();
    if (ma_sound_init_from_file(g_engine, AssetPath(clip).c_str(), MA_SOUND_FLAG_STREAM, nullptr, nullptr, s.get()) != MA_SUCCESS) {
        EMBER_WARN("Could not open audio '%s'", clip.c_str());
        return 0;
    }
    ma_sound_set_looping(s.get(), MA_TRUE);
    ma_sound_set_volume(s.get(), volume);
    ma_sound_start(s.get());
    int h = g_nextHandle++;
    g_loops[h] = std::move(s);
    return h;
}

void Audio::Stop(int handle) {
    auto it = g_loops.find(handle);
    if (it == g_loops.end()) return;
    ma_sound_uninit(it->second.get());
    g_loops.erase(it);
}

void Audio::StopAll() {
    for (auto& [h, s] : g_loops) ma_sound_uninit(s.get());
    g_loops.clear();
    for (auto& s : g_oneShots) ma_sound_uninit(s.get());
    g_oneShots.clear();
}

void Audio::SetMasterVolume(float v) { if (g_engine) ma_engine_set_volume(g_engine, v); }
bool Audio::Available() { return g_engine != nullptr; }

} // namespace ember
