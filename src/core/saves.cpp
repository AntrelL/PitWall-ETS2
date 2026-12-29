#include "saves.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <string_view>
#include "save_cipher.h"

namespace pitwall {

// XP per level step in ETS2; the last step repeats. Source: TS SE Tool (LIPtoH), ETS2 table.
static constexpr int kSteps[] = {200, 500, 700, 900, 1000, 1100, 1300, 1600, 1700, 2100, 2300, 2600, 2700, 2900, 3000,
                                 3100, 3400, 3700, 4000, 4300, 4600, 4700, 4900, 5200, 5700, 5900, 6000, 6200, 6600, 6800};
static int step(int i) { return kSteps[std::min<size_t>(i, std::size(kSteps) - 1)]; }

int64_t levelToXp(int level) {
    int64_t xp = 0;
    for (int i = 0; i < level; ++i) xp += step(i);
    return xp;
}
int xpToLevel(int64_t xp) {
    int level = 0;
    for (int64_t need = step(0); xp >= need && level < 100000; need += step(level)) ++level;
    return level;
}

bool isTextSave(const std::string& data) { return data.compare(0, 8, "SiiNunit") == 0 || data.compare(0, 11, "\xEF\xBB\xBFSiiNunit") == 0; }

std::optional<std::string> readSave(const fs::path& file) {
    auto data = readFile(file);
    if (data && isWrappedSave(*data)) return unwrapSave(*data);
    return data;
}

static bool findValue(const std::string& data, const std::string& name, size_t& from, size_t& to) {
    const std::string key = name + ":";
    for (size_t p = data.find(key); p != std::string::npos; p = data.find(key, p + 1)) {
        if (p > 0 && data[p - 1] != ' ' && data[p - 1] != '\t' && data[p - 1] != '\n') continue;
        from = data.find_first_not_of(" \t", p + key.size());
        if (from == std::string::npos) return false;
        to = from + (data[from] == '-');
        const size_t digits = to;
        while (to < data.size() && data[to] >= '0' && data[to] <= '9') ++to;
        if (to > digits) return true;
    }
    return false;
}

std::optional<int64_t> saveValue(const std::string& data, const std::string& name) {
    size_t a, b;
    if (!findValue(data, name, a, b) || b - a > 18) return std::nullopt;
    return std::stoll(data.substr(a, b - a));
}
bool setSaveValue(std::string& data, const std::string& name, int64_t value) {
    size_t a, b;
    if (!findValue(data, name, a, b)) return false;
    data.replace(a, b - a, std::to_string(value));
    return true;
}

static bool findVar(const std::string& text, const std::string& name, size_t& a, size_t& b) {
    const std::string key = "uset " + name + " \"";
    a = text.find(key);
    if (a == std::string::npos) return false;
    a += key.size();
    b = text.find('"', a);
    return b != std::string::npos;
}
std::optional<std::string> configVar(const std::string& text, const std::string& name) {
    size_t a, b;
    if (!findVar(text, name, a, b)) return std::nullopt;
    return text.substr(a, b - a);
}
std::string setConfigVars(std::string text, const std::vector<std::pair<std::string, std::string>>& vars) {
    for (const auto& [name, value] : vars) {
        size_t a, b;
        if (findVar(text, name, a, b)) text.replace(a, b - a, value);
        else {
            if (!text.empty() && text.back() != '\n') text += "\r\n";
            text += "uset " + name + " \"" + value + "\"\r\n";
        }
    }
    return text;
}

// Profile folders are named with the hex of the UTF-8 profile name.
static std::string profileName(const std::string& hex) {
    std::string out;
    if (hex.empty() || hex.size() % 2 || hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return hex;
    for (size_t i = 0; i < hex.size(); i += 2) out += static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16));
    return out;
}

// What the list shows of a save. Unpacking takes about 0.1 s, so files that did not change are not read again.
struct Glance { fs::file_time_type time; uintmax_t size = 0; bool text = false; std::optional<int64_t> money, xp; };
static Glance glance(const fs::path& file) {
    static std::mutex lock;
    static std::map<fs::path, Glance> known;
    std::error_code ec;
    Glance g; g.time = fs::last_write_time(file, ec); g.size = fs::file_size(file, ec);
    { std::lock_guard hold(lock); if (const auto it = known.find(file); it != known.end() && it->second.time == g.time && it->second.size == g.size) return it->second; }
    if (const auto data = readSave(file); data && isTextSave(*data)) { g.text = true; g.money = saveValue(*data, "money_account"); g.xp = saveValue(*data, "experience_points"); }
    std::lock_guard hold(lock);
    return known[file] = g;
}

nlohmann::json listProfiles(const fs::path& docs) {
    auto profiles = nlohmann::json::array();
    std::error_code ec;
    for (const char* kind : {"profiles", "steam_profiles"}) {
        for (const auto& p : fs::directory_iterator(docs / kind, ec)) {
            if (!p.is_directory(ec)) continue;
            auto saves = nlohmann::json::array();
            std::vector<std::pair<fs::file_time_type, nlohmann::json>> found;
            std::vector<fs::path> files;
            for (const auto& s : fs::directory_iterator(p.path() / "save", ec)) {
                const fs::path file = s.path() / "game.sii";
                if (!fs::is_regular_file(file, ec)) continue;
                files.push_back(file);
            }
            // A few at a time: a profile may hold dozens of saves.
            std::vector<Glance> seen(files.size());
            std::atomic<size_t> next{0};
            std::vector<std::future<void>> work;
            for (size_t i = 0; i < std::min<size_t>(files.size(), 4); ++i) work.push_back(std::async(std::launch::async, [&] { for (size_t n; (n = next++) < files.size();) seen[n] = glance(files[n]); }));
            for (auto& w : work) w.get();
            for (size_t i = 0; i < files.size(); ++i) {
                const Glance& g = seen[i];
                const fs::path folder = files[i].parent_path();
                nlohmann::json j{{"path", pathUtf8(fs::relative(folder, docs, ec))}, {"folder", pathUtf8(folder.filename())}, {"text", g.text}};
                j["ageMinutes"] = std::chrono::duration_cast<std::chrono::minutes>(fs::file_time_type::clock::now() - g.time).count();
                if (g.money) j["money"] = *g.money;
                if (g.xp) { j["xp"] = *g.xp; j["level"] = xpToLevel(*g.xp); }
                found.push_back({g.time, std::move(j)});
            }
            std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            for (auto& f : found) saves.push_back(std::move(f.second));
            std::string name = profileName(pathUtf8(p.path().filename()));
            profiles.push_back({{"name", name}, {"steamCloud", std::string(kind) == "steam_profiles"}, {"saves", std::move(saves)}});
        }
    }
    return profiles;
}

void applySave(const fs::path& docs, const std::string& relative, std::optional<int64_t> money, std::optional<int64_t> xp) {
    std::error_code ec;
    const fs::path dir = fs::weakly_canonical(docs / pathFromUtf8(relative), ec);
    const fs::path rel = fs::relative(dir, fs::weakly_canonical(docs, ec), ec);
    if (rel.empty() || *rel.begin() == "..") throw std::runtime_error("Некорректный путь сохранения");
    const fs::path game = dir / "game.sii", info = dir / "info.sii";
    if (!fs::is_regular_file(game, ec)) throw std::runtime_error("Файл сохранения не найден");
    auto data = readSave(game);
    if (!data) throw std::runtime_error("Файл сохранения не читается");
    if (!isTextSave(*data)) throw std::runtime_error("Сохранение в двоичном формате. Включите текстовый формат и сохранитесь в игре ещё раз");
    if (money && !setSaveValue(*data, "money_account", *money)) throw std::runtime_error("В сохранении не найден счёт игрока");
    if (xp && !setSaveValue(*data, "experience_points", *xp)) throw std::runtime_error("В сохранении не найден опыт игрока");

    const std::string stamp = ".pitwall-" + newId() + ".bak";
    fs::path backup = game; backup += stamp;
    if (!fs::copy_file(game, backup, ec)) throw std::runtime_error("Не удалось сделать резервную копию, сохранение не изменено");
    if (!writeFileAtomic(game, *data)) throw std::runtime_error("Не удалось записать сохранение. Закройте игру и повторите");

    // info.sii feeds the save list in the menu; it is cosmetic, so failures are ignored.
    if (auto text = readSave(info); text && isTextSave(*text)) {
        bool changed = false;
        if (money) changed |= setSaveValue(*text, "info_money_account", *money);
        if (xp) changed |= setSaveValue(*text, "info_players_experience", *xp);
        if (changed) { fs::path b = info; b += stamp; if (fs::copy_file(info, b, ec)) writeFileAtomic(info, *text); }
    }
}

int serviceVehicles(std::string& data, bool repair, double fuel) {
    // The game writes numbers with a fraction as the bits of a float.
    char tank[16] = "1";
    if (fuel < 1) { const float f = float(std::max(0.0, fuel)); uint32_t bits; std::memcpy(&bits, &f, 4); std::snprintf(tank, sizeof tank, "&%08x", bits); }
    // Calls f(type and id of the unit, start of the value, end of the value, name) for every "name: value" line.
    const auto each = [&](auto f) {
        std::string type, id;
        for (size_t a = 0; a < data.size();) {
            size_t b = data.find('\n', a); if (b == std::string::npos) b = data.size();
            size_t e = b; if (e > a && data[e - 1] == '\r') --e;
            const std::string_view line(data.data() + a, e - a);
            const size_t c = line.find(':');
            if (line == "}") type.clear();
            else if (c != std::string_view::npos && line.ends_with("{") && line[0] != ' ') {
                type = std::string(line.substr(0, line.find_last_not_of(' ', c - 1) + 1));
                const size_t i = line.find_first_not_of(' ', c + 1), j = line.find(' ', i);
                id = std::string(line.substr(i, j == std::string_view::npos ? line.size() - 1 - i : j - i));
            } else if (c != std::string_view::npos && !type.empty() && line[0] == ' ' && c + 2 <= line.size()) {
                const size_t shift = f(type, id, std::string(line.substr(1, c - 1)), a + c + 2, e);
                b += shift;                                                    // wraps around when the line became shorter
            }
            a = b + 1;
        }
    };
    std::set<std::string> own;
    each([&](const std::string& type, const std::string&, const std::string& name, size_t a, size_t b) -> size_t {
        if ((type == "player_vehicles" && name == "vehicle") || (type == "player" && (name == "my_truck" || name == "assigned_truck")))
            if (const std::string v = data.substr(a, b - a); v != "null") own.insert(v);
        return 0;
    });
    std::set<std::string> done;
    each([&](const std::string&, const std::string& id, const std::string& name, size_t a, size_t b) -> size_t {
        if (!own.count(id)) return 0;
        // "wheels_wear: 4" is the length of the list, its members are "wheels_wear[0]" and so on.
        const std::string bare = name.substr(0, name.find('['));
        const bool wear = (bare.ends_with("_wear") || bare.ends_with("_wear_unfixable")) && (!bare.starts_with("wheels_") || bare != name);
        const char* to = repair && wear ? "0" : fuel >= 0 && name == "fuel_relative" ? tank : nullptr;
        if (wear || name == "fuel_relative") done.insert(id);
        if (!to) return 0;
        data.replace(a, b - a, to);
        return std::strlen(to) - (b - a);
    });
    return int(done.size());
}

SaveFile latestSave(const fs::path& docs) {
    std::error_code ec;
    fs::path latest; fs::file_time_type time{};
    for (const char* kind : {"profiles", "steam_profiles"}) for (const auto& p : fs::directory_iterator(docs / kind, ec))
        for (std::error_code e; const auto& s : fs::directory_iterator(p.path() / "save", e)) {
            const fs::path f = s.path() / "game.sii";
            if (!fs::is_regular_file(f, e)) continue;
            if (const auto t = fs::last_write_time(f, e); latest.empty() || t > time) { latest = f; time = t; }
        }
    return {latest, time};
}

std::string serviceSave(const fs::path& latest, bool repair, double fuel) {
    std::error_code ec;
    if (latest.empty()) throw std::runtime_error("Файл сохранения не найден");
    auto data = readSave(latest);
    if (!data) throw std::runtime_error("Файл сохранения не читается");
    if (!isTextSave(*data)) throw std::runtime_error("Сохранение в двоичном формате. Включите текстовый формат и сохранитесь в игре ещё раз");
    if (!serviceVehicles(*data, repair, fuel)) throw std::runtime_error("В последнем сохранении у пилота нет своей машины");
    // One copy per save: pit stops are frequent and the previous state is all one may want back.
    fs::path backup = latest; backup += ".pitwall-pit.bak";
    if (!fs::copy_file(latest, backup, fs::copy_options::overwrite_existing, ec)) throw std::runtime_error("Не удалось сделать резервную копию, сохранение не изменено");
    if (!writeFileAtomic(latest, *data)) throw std::runtime_error("Не удалось записать сохранение. Закройте игру и повторите");
    return pathUtf8(latest.parent_path().filename());
}

} // namespace pitwall
