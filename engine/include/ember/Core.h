#pragma once
// Ember Engine - core utilities: logging, timing, memory stats.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <functional>

namespace ember {

enum class LogLevel { Info, Warn, Error };

struct LogEntry {
    LogLevel level;
    std::string text;
};

class Log {
public:
    static void Write(LogLevel level, const char* fmt, ...);
    static const std::vector<LogEntry>& Entries();
    static void Clear();
};

#define EMBER_INFO(...)  ::ember::Log::Write(::ember::LogLevel::Info, __VA_ARGS__)
#define EMBER_WARN(...)  ::ember::Log::Write(::ember::LogLevel::Warn, __VA_ARGS__)
#define EMBER_ERROR(...) ::ember::Log::Write(::ember::LogLevel::Error, __VA_ARGS__)

// Resident memory of the current process in megabytes (0 if unknown).
double ProcessMemoryMB();

// Path helper: resolves a path like "textures/crate.png" inside the assets folder.
std::string AssetPath(const std::string& relative);
// Force a specific assets folder (the editor uses the project's source assets).
void SetAssetRoot(const std::string& root);
const std::string& AssetRoot();
// A game project folder (levels, its own models / textures / sounds). Files there win over the engine's
// assets with the same relative path. Empty = no project.
void SetProjectRoot(const std::string& root);
const std::string& ProjectRoot();

// If an "assets" folder sits next to the executable, make that the working directory
// (so double-clicking, shortcuts and drag-and-drop all find the game data).
void UseExecutableDirectory();
std::string GetExecutableDir();          // folder of the running program

// Read a whole text file; returns false if missing.
bool ReadTextFile(const std::string& path, std::string& out);
bool WriteTextFile(const std::string& path, const std::string& data);

struct FrameStats {
    float frameMs = 0.0f;
    float fps = 0.0f;
    uint32_t drawCalls = 0;
    uint32_t triangles = 0;
    uint32_t sprites = 0;
};

FrameStats& Stats();

// Name of the GPU actually used for rendering (e.g. "NVIDIA GeForce RTX 3060/PCIe/SSE2").
const std::string& GpuName();
void SetGpuName(const std::string& name);

} // namespace ember
