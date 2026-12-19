// Minimal .zip writer (deflate from stb_image_write) and reader of names.
#include "ember/Zip.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>

extern "C" unsigned char* stbi_zlib_compress(unsigned char* data, int data_len, int* out_len, int quality);

namespace fs = std::filesystem;

namespace ember {

namespace {

uint32_t Crc32(const unsigned char* p, size_t n) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

// already packed: squeezing again only costs time
bool Packed(const std::string& name) {
    std::string e = fs::path(name).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    for (const char* x : {".png", ".jpg", ".jpeg", ".ogg", ".mp3", ".mp4", ".zip", ".glb", ".webp", ".flac", ".gz", ".ktx2", ".basis"})
        if (e == x) return true;
    return false;
}

struct Out {
    std::ofstream f;
    void U16(uint16_t v) { unsigned char b[2] = {(unsigned char)v, (unsigned char)(v >> 8)}; f.write((const char*)b, 2); }
    void U32(uint32_t v) { unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)}; f.write((const char*)b, 4); }
};

struct Central {
    std::string name;
    uint32_t crc, csize, usize, offset, attr;
    uint16_t method;
};

}   // namespace

std::vector<ZipEntry> ZipFolderEntries(const std::string& folder, const std::string& prefix) {
    std::vector<ZipEntry> out;
    std::error_code ec;
    for (auto& e : fs::recursive_directory_iterator(folder, ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::string rel = fs::relative(e.path(), folder, ec).generic_string();
        out.push_back({e.path().string(), prefix.empty() ? rel : prefix + "/" + rel});
    }
    std::sort(out.begin(), out.end(), [](const ZipEntry& a, const ZipEntry& b) { return a.name < b.name; });
    return out;
}

bool WriteZip(const std::string& zipPath, const std::vector<ZipEntry>& files, std::string& error,
              const std::function<bool(int, int)>& progress) {
    Out o;
    o.f.open(fs::u8path(zipPath), std::ios::binary | std::ios::trunc);
    if (!o.f) { error = "Could not write " + zipPath; return false; }
    std::time_t now = std::time(nullptr);
    std::tm t = *std::localtime(&now);
    uint16_t dosTime = (uint16_t)((t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec / 2));
    uint16_t dosDate = (uint16_t)(((t.tm_year - 80) << 9) | ((t.tm_mon + 1) << 5) | t.tm_mday);
    std::vector<Central> central;
    std::vector<unsigned char> data;
    int done = 0;
    for (auto& z : files) {
        std::ifstream in(fs::u8path(z.source), std::ios::binary);
        if (!in) { error = "Could not read " + z.source; return false; }
        data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        if (data.size() > 0x7FFFFFF0u) { error = z.source + " is too big for a zip"; return false; }
        Central c;
        c.name = z.name;
        c.crc = Crc32(data.data(), data.size());
        c.usize = (uint32_t)data.size();
        c.method = 0;
        unsigned char* packed = nullptr;
        int plen = 0;
        if (data.size() > 128 && !Packed(z.name)) {
            packed = stbi_zlib_compress(data.data(), (int)data.size(), &plen, 6);
            if (packed && plen > 6 && (size_t)(plen - 6) < data.size()) c.method = 8;   // raw deflate: no zlib header, no adler
        }
        c.csize = c.method == 8 ? (uint32_t)(plen - 6) : c.usize;
        std::error_code ec;
        auto perms = fs::status(fs::u8path(z.source), ec).permissions();
        bool exec = !ec && (perms & fs::perms::owner_exec) != fs::perms::none;
        c.attr = (uint32_t)((exec ? 0100755 : 0100644) << 16);
        c.offset = (uint32_t)o.f.tellp();
        o.U32(0x04034b50); o.U16(20); o.U16(0x0800); o.U16(c.method); o.U16(dosTime); o.U16(dosDate);
        o.U32(c.crc); o.U32(c.csize); o.U32(c.usize); o.U16((uint16_t)c.name.size()); o.U16(0);
        o.f.write(c.name.data(), (std::streamsize)c.name.size());
        if (c.method == 8) o.f.write((const char*)packed + 2, c.csize);
        else o.f.write((const char*)data.data(), (std::streamsize)data.size());
        std::free(packed);
        central.push_back(std::move(c));
        if (!o.f) { error = "Could not write " + zipPath + " (disk full?)"; return false; }
        if (o.f.tellp() > (std::streamoff)0xFFFFFFF0u) { error = "The zip would be bigger than 4 GB"; return false; }
        if (progress && !progress(++done, (int)files.size())) { error = "Stopped"; return false; }
    }
    uint32_t cdStart = (uint32_t)o.f.tellp();
    for (auto& c : central) {
        o.U32(0x02014b50); o.U16(0x031E); o.U16(20); o.U16(0x0800); o.U16(c.method); o.U16(dosTime); o.U16(dosDate);
        o.U32(c.crc); o.U32(c.csize); o.U32(c.usize); o.U16((uint16_t)c.name.size()); o.U16(0); o.U16(0); o.U16(0); o.U16(0);
        o.U32(c.attr); o.U32(c.offset);
        o.f.write(c.name.data(), (std::streamsize)c.name.size());
    }
    uint32_t cdSize = (uint32_t)o.f.tellp() - cdStart;
    o.U32(0x06054b50); o.U16(0); o.U16(0); o.U16((uint16_t)central.size()); o.U16((uint16_t)central.size());
    o.U32(cdSize); o.U32(cdStart); o.U16(0);
    o.f.close();
    if (central.size() > 0xFFFF) { error = "Too many files for a zip (more than 65535)"; return false; }
    return true;
}

bool ListZip(const std::string& zipPath, std::vector<std::string>& names) {
    names.clear();
    std::ifstream in(fs::u8path(zipPath), std::ios::binary);
    if (!in) return false;
    std::vector<unsigned char> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (d.size() < 22) return false;
    auto u16 = [&](size_t p) { return (uint32_t)d[p] | ((uint32_t)d[p + 1] << 8); };
    auto u32 = [&](size_t p) { return u16(p) | (u16(p + 2) << 16); };
    size_t e = d.size() - 22;
    while (e > 0 && u32(e) != 0x06054b50) --e;
    if (u32(e) != 0x06054b50) return false;
    uint32_t count = u16(e + 10), p = u32(e + 16);
    for (uint32_t i = 0; i < count; ++i) {
        if (p + 46 > d.size() || u32(p) != 0x02014b50) return false;
        uint32_t n = u16(p + 28), x = u16(p + 30), c = u16(p + 32);
        names.emplace_back((const char*)&d[p + 46], n);
        p += 46 + n + x + c;
    }
    return true;
}

}   // namespace ember
