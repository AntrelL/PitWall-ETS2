#include "saves.h"
#include <algorithm>
#include <chrono>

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

nlohmann::json listProfiles(const fs::path& docs) {
    auto profiles = nlohmann::json::array();
    std::error_code ec;
    for (const char* kind : {"profiles", "steam_profiles"}) {
        for (const auto& p : fs::directory_iterator(docs / kind, ec)) {
            if (!p.is_directory(ec)) continue;
            auto saves = nlohmann::json::array();
            std::vector<std::pair<fs::file_time_type, nlohmann::json>> found;
            for (const auto& s : fs::directory_iterator(p.path() / "save", ec)) {
                const fs::path file = s.path() / "game.sii";
                const auto data = readFile(file);
                if (!data) continue;
                nlohmann::json j{{"path", pathUtf8(fs::relative(s.path(), docs, ec))}, {"folder", pathUtf8(s.path().filename())}, {"text", isTextSave(*data)}};
                const auto mtime = fs::last_write_time(file, ec);
                j["ageMinutes"] = std::chrono::duration_cast<std::chrono::minutes>(fs::file_time_type::clock::now() - mtime).count();
                if (isTextSave(*data)) {
                    if (const auto m = saveValue(*data, "money_account")) j["money"] = *m;
                    if (const auto x = saveValue(*data, "experience_points")) { j["xp"] = *x; j["level"] = xpToLevel(*x); }
                }
                found.push_back({mtime, std::move(j)});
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
    auto data = readFile(game);
    if (!data) throw std::runtime_error("Файл сохранения не найден");
    if (!isTextSave(*data)) throw std::runtime_error("Сохранение зашифровано. Включите текстовый формат и сохранитесь в игре ещё раз");
    if (money && !setSaveValue(*data, "money_account", *money)) throw std::runtime_error("В сохранении не найден счёт игрока");
    if (xp && !setSaveValue(*data, "experience_points", *xp)) throw std::runtime_error("В сохранении не найден опыт игрока");

    const std::string stamp = ".pitwall-" + newId() + ".bak";
    fs::path backup = game; backup += stamp;
    if (!fs::copy_file(game, backup, ec)) throw std::runtime_error("Не удалось сделать резервную копию, сохранение не изменено");
    if (!writeFileAtomic(game, *data)) throw std::runtime_error("Не удалось записать сохранение. Закройте игру и повторите");

    // info.sii feeds the save list in the menu; it is cosmetic, so failures are ignored.
    if (auto text = readFile(info); text && isTextSave(*text)) {
        bool changed = false;
        if (money) changed |= setSaveValue(*text, "info_money_account", *money);
        if (xp) changed |= setSaveValue(*text, "info_players_experience", *xp);
        if (changed) { fs::path b = info; b += stamp; if (fs::copy_file(info, b, ec)) writeFileAtomic(info, *text); }
    }
}

} // namespace pitwall
