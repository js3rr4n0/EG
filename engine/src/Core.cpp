#include "ember/Core.h"

#include <cstdarg>
#include <fstream>
#include <sstream>
#include <filesystem>

#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #include <psapi.h>
#elif defined(__APPLE__)
  #include <mach/mach.h>
#elif defined(__ANDROID__)
  #include <android/log.h>
#endif

namespace ember {

#ifdef __ANDROID__
void AndroidKeepLog(const char* tag, const char* line);   // engine/android/AndroidMain.cpp: the last lines, for the report after a crash
#endif

static std::vector<LogEntry> g_log;

void Log::Write(LogLevel level, const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    const char* tag = level == LogLevel::Info ? "info" : level == LogLevel::Warn ? "warn" : "error";
#ifdef __ANDROID__
    __android_log_print(level == LogLevel::Error ? ANDROID_LOG_ERROR : level == LogLevel::Warn ? ANDROID_LOG_WARN : ANDROID_LOG_INFO, "ember", "%s", buf);
    AndroidKeepLog(tag, buf);
#else
    std::fprintf(level == LogLevel::Error ? stderr : stdout, "[ember:%s] %s\n", tag, buf);
#endif
    if (g_log.size() > 2000) g_log.erase(g_log.begin(), g_log.begin() + 500);
    g_log.push_back({level, buf});
}

const std::vector<LogEntry>& Log::Entries() { return g_log; }
void Log::Clear() { g_log.clear(); }

double ProcessMemoryMB() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return pmc.WorkingSetSize / (1024.0 * 1024.0);
    return 0.0;
#elif defined(__APPLE__)
    mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS)
        return info.resident_size / (1024.0 * 1024.0);
    return 0.0;
#else
    std::ifstream f("/proc/self/statm");
    long pages = 0, resident = 0;
    if (f >> pages >> resident) return resident * 4096.0 / (1024.0 * 1024.0);
    return 0.0;
#endif
}

static std::string g_assetRoot;
void SetAssetRoot(const std::string& root) { g_assetRoot = root; }
const std::string& AssetRoot() {
    if (g_assetRoot.empty()) {
        namespace fs = std::filesystem;
        if (fs::exists("assets")) g_assetRoot = "assets";
#ifdef EMBER_ASSET_DIR
        else g_assetRoot = EMBER_ASSET_DIR;
#endif
    }
    return g_assetRoot;
}

static std::string g_projectRoot;
void SetProjectRoot(const std::string& root) { g_projectRoot = root; }
const std::string& ProjectRoot() { return g_projectRoot; }

std::string AssetPath(const std::string& relative) {
    namespace fs = std::filesystem;
    if (!g_projectRoot.empty() && !relative.empty()) {
        std::error_code ec;
        fs::path p = fs::path(g_projectRoot) / relative;
        if (fs::exists(p, ec)) return p.string();
    }
    if (!g_assetRoot.empty()) {
        fs::path p = fs::path(g_assetRoot) / relative;
        if (fs::exists(p) || !fs::exists(relative)) return p.string();
    }
    if (fs::exists(relative)) return relative;
    fs::path local = fs::path("assets") / relative;
    if (fs::exists(local)) return local.string();
#ifdef EMBER_ASSET_DIR
    fs::path src = fs::path(EMBER_ASSET_DIR) / relative;
    if (fs::exists(src)) return src.string();
#endif
    return local.string();
}

std::string GetExecutableDir() {
    namespace fs = std::filesystem;
    fs::path exe;
#if defined(_WIN32)
    wchar_t buf[MAX_PATH];
    if (GetModuleFileNameW(nullptr, buf, MAX_PATH)) exe = fs::path(buf);
#elif defined(__linux__)
    std::error_code e1;
    exe = fs::read_symlink("/proc/self/exe", e1);
#endif
    if (exe.empty()) return fs::current_path().string();
    return exe.parent_path().string();
}

void UseExecutableDirectory() {
    namespace fs = std::filesystem;
    fs::path dir = GetExecutableDir();
    std::error_code ec;
    if (fs::exists(dir / "assets", ec)) fs::current_path(dir, ec);
}

bool ReadTextFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool WriteTextFile(const std::string& path, const std::string& data) {
    std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << data;
    return true;
}

static FrameStats g_stats;
FrameStats& Stats() { return g_stats; }
static std::string g_gpuName;
const std::string& GpuName() { return g_gpuName; }
void SetGpuName(const std::string& n) { g_gpuName = n; }

} // namespace ember
