#pragma once
#include <glm/glm.hpp>
#include <string>

namespace ember {

// Sound on top of miniaudio: wav, mp3, flac and ogg; sounds in 3D around the listener; music that crossfades;
// volume groups the player sets in the menu. Safe to call when no device exists.
enum SoundGroup { kSoundEffects = 0, kSoundMusic = 1, kSoundAmbience = 2 };

class Audio {
public:
    static bool Init();
    static void Shutdown();
    static void Suspend(bool on);      // the phone put the game away: silence until it comes back
    // one-shots: fire and forget (pitch 1 = as recorded)
    static void Play(const std::string& clip, float volume = 1.0f, float pitch = 1.0f);
    static void PlayAt(const std::string& clip, const glm::vec3& position, float volume = 1.0f, float range = 25.0f, float pitch = 1.0f,
                       int group = kSoundEffects);
    // loops: return a handle (0 = failed)
    static int PlayLoop(const std::string& clip, float volume = 1.0f, int group = kSoundEffects);
    static int PlayLoopAt(const std::string& clip, const glm::vec3& position, float volume = 1.0f, float range = 25.0f, int group = kSoundAmbience);
    static void SetLoopPosition(int handle, const glm::vec3& position);
    static void SetLoopVolume(int handle, float volume);
    static void Stop(int handle, float fadeSeconds = 0.0f);
    static void StopAll();
    // music: one track at a time, the old one fades out while the new one fades in ("" = silence)
    static void PlayMusic(const std::string& clip, float volume = 1.0f, float fadeSeconds = 2.0f);
    static const std::string& Music();
    // where the ears are (the camera)
    static void SetListener(const glm::vec3& position, const glm::vec3& forward);
    static void SetMasterVolume(float v);
    static void SetGroupVolume(int group, float v);
    static bool Available();
    static void Update();              // frees finished sounds (called by the scene)
};

} // namespace ember
