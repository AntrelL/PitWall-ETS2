// The Windows version of the game under Proton or Wine: its folders are inside a prefix.
#include "game.h"
#include <cctype>
#include <cstdlib>
#include <set>
#include <stdexcept>
#include <unistd.h>

namespace pitwall::game {
static const std::string kName = "Euro Truck Simulator 2";
static fs::path home() { const char* h = std::getenv("HOME"); return h ? h : "/"; }

static std::vector<fs::path> libraries() {
    std::vector<fs::path> out; std::set<std::string> seen; std::error_code ec;
    const auto add = [&](const fs::path& p) { const fs::path real = fs::canonical(p, ec); if (!ec && fs::is_directory(real / "steamapps", ec) && seen.insert(real.string()).second) out.push_back(real); };
    for (const char* s : {".steam/steam", ".steam/root", ".local/share/Steam", ".var/app/com.valvesoftware.Steam/.local/share/Steam", ".var/app/com.valvesoftware.Steam/data/Steam", "snap/steam/common/.local/share/Steam"}) add(home() / s);
    for (size_t i = 0, n = out.size(); i < n; ++i) {
        const std::string vdf = readFile(out[i] / "steamapps" / "libraryfolders.vdf").value_or("");
        for (size_t p = vdf.find("\"path\""); p != std::string::npos; p = vdf.find("\"path\"", p + 6)) {
            const size_t a = vdf.find('"', p + 6), b = a == std::string::npos ? a : vdf.find('"', a + 1);
            if (b == std::string::npos) break;
            add(vdf.substr(a + 1, b - a - 1));
        }
    }
    return out;
}

fs::path locate() {
    for (const fs::path& l : libraries()) if (const fs::path g = l / "steamapps" / "common" / kName; isGameFolder(g)) return g;
    return {};
}

// Steam gives every game a prefix of its own, also to games added by hand; other launchers have theirs. The one used last is right.
fs::path documents() {
    static fs::path found; std::error_code ec;
    if (!found.empty() && fs::is_directory(found, ec)) return found;
    if (const char* own = std::getenv("PITWALL_GAME_DOCUMENTS")) return found = own;
    std::vector<fs::path> prefixes{home() / ".wine"};
    const auto children = [&](const fs::path& p) { for (fs::directory_iterator i(p, ec), e; !ec && i != e; i.increment(ec)) { prefixes.push_back(i->path()); prefixes.push_back(i->path() / "pfx"); } };
    for (const fs::path& l : libraries()) children(l / "steamapps" / "compatdata");
    for (const char* p : {"Games", "Games/Heroic/Prefixes", "Games/Heroic/Prefixes/default", ".local/share/lutris/prefixes", ".var/app/com.usebottles.bottles/data/bottles/bottles", ".local/share/bottles/bottles"}) children(home() / p);
    fs::file_time_type newest{};
    for (const fs::path& p : prefixes) {
        const fs::path users = p / "drive_c" / "users";
        for (fs::directory_iterator i(users, ec), e; !ec && i != e; i.increment(ec)) for (const char* d : {"Documents", "My Documents"}) {
            std::error_code x; const fs::path docs = i->path() / d / kName;
            if (!fs::is_directory(docs, x)) continue;
            auto t = fs::last_write_time(docs / "config.cfg", x); if (x) t = fs::file_time_type::min();
            if (found.empty() || t > newest) { found = docs; newest = t; }
        }
        ec.clear();
    }
    if (!found.empty()) return found;
    return home() / ".local/share" / kName;              // the native version, or a game that has never been started
}

// The drives of Wine are links beside "drive_c". A link may be missing where the launcher maps them itself: mods lie in the documents then.
fs::path hostPath(const std::string& seen) {
    std::error_code ec;
    if (seen.starts_with("/")) return fs::exists(seen, ec) ? fs::path(seen) : fs::path();
    if (seen.size() < 3 || seen[1] != ':') return {};
    const std::string docs = documents().string(), rest = seen.substr(3);
    const size_t c = docs.find("/drive_c/");
    std::vector<fs::path> tries;
    if (c != std::string::npos) {
        tries.push_back(fs::path(docs.substr(0, c)) / "dosdevices" / (std::string(1, char(std::tolower(seen[0]))) + ":") / rest);
        if (seen[0] == 'C' || seen[0] == 'c') tries.push_back(fs::path(docs.substr(0, c)) / "drive_c" / rest);
    }
    if (seen[0] == 'Z' || seen[0] == 'z') tries.push_back("/" + rest);
    tries.push_back(fs::path(docs) / "mod" / fs::path(rest).filename());
    for (const fs::path& p : tries) if (fs::exists(p, ec)) return p;
    return {};
}

bool isRunning() {
    std::error_code ec;
    for (fs::directory_iterator i("/proc", ec), e; !ec && i != e; i.increment(ec)) {
        const std::string n = i->path().filename().string();
        if (n.find_first_not_of("0123456789") != std::string::npos) continue;
        const std::string cmd = readFile(i->path() / "cmdline").value_or(""), first = cmd.substr(0, cmd.find('\0'));
        if (first.ends_with("eurotrucks2.exe") || first.ends_with("/eurotrucks2")) return true;
    }
    return false;
}

void sendConsole(const std::vector<std::string>&) { throw std::runtime_error("На Linux команды в консоль игры пока не отправляются: введите их в игре сами"); }
}
