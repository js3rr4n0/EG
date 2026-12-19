#pragma once
// Writes .zip files (to share a finished game as one file). Pictures, sounds and models that are already
// packed are stored as they are; text, programs and raw data are squeezed.
#include <functional>
#include <string>
#include <vector>

namespace ember {

struct ZipEntry {
    std::string source;   // file on disk
    std::string name;     // name inside the zip ("My Game/assets/levels/main.scene.json")
};

// progress(done, total) is called after each file; return false from it to stop.
bool WriteZip(const std::string& zipPath, const std::vector<ZipEntry>& files, std::string& error,
              const std::function<bool(int, int)>& progress = {});

// every file under a folder, named "<prefix>/<path inside the folder>"
std::vector<ZipEntry> ZipFolderEntries(const std::string& folder, const std::string& prefix);

// reads the names inside a zip (for checks)
bool ListZip(const std::string& zipPath, std::vector<std::string>& names);

}   // namespace ember
