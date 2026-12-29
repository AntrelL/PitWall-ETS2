#include "files.h"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <random>

namespace pitwall {

std::optional<std::string> readFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(f), {});
}

bool writeFileAtomic(const fs::path& p, const std::string& data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p; tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(data.data(), static_cast<std::streamsize>(data.size()));
        f.flush();
        if (!f) { f.close(); fs::remove(tmp, ec); return false; }
    }
    fs::rename(tmp, p, ec);
    if (ec) { std::error_code ignored; fs::remove(tmp, ignored); return false; }
    return true;
}

std::string pathUtf8(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); }
fs::path pathFromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

static std::string localTime(const char* format) {
    const std::time_t t = std::time(nullptr);
    char b[40];
    std::strftime(b, sizeof b, format, std::localtime(&t));
    return b;
}
std::string nowIso() { return localTime("%Y-%m-%dT%H:%M:%S"); }
std::string newId() {
    static std::mt19937 rng{std::random_device{}()};
    char tail[8];
    std::snprintf(tail, sizeof tail, "%05x", static_cast<unsigned>(rng() & 0xFFFFF));
    return localTime("%Y%m%d-%H%M%S-") + tail;
}
bool safeId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id) if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') return false;
    return true;
}
}
