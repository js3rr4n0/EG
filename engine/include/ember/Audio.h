#pragma once
#include <string>

namespace ember {

// Small audio layer on top of miniaudio. Safe to call when no device exists.
class Audio {
public:
    static bool Init();
    static void Shutdown();
    static void Play(const std::string& clip, float volume = 1.0f);   // fire-and-forget
    static int PlayLoop(const std::string& clip, float volume = 1.0f); // returns handle
    static void Stop(int handle);
    static void StopAll();
    static void SetMasterVolume(float v);
    static bool Available();
};

} // namespace ember
