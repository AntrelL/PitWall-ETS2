// Command line for car setups: the same data and the same rules as the section "Garage". See docs/GARAGE.md.
// A running PitWall notices the changes within a second.
#include "game.h"
#include "setups.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

using namespace pitwall;
namespace {
const char* kHelp = R"(car.exe <command>            answers with JSON, errors go to stderr with exit code 1
  list                                 cars, their setups, whether the mod in the game is up to date
  show <car>                           factory values, the setup in use, rev zones, speed in every gear, what looks wrong
  fields                               every value that can be changed, with its limits
  set <car> part.key=value ...         changes the setup in use, or --setup NAME (created when missing, then used)
                                       part: engine, transmission, chassis, physics; value: JSON or the word factory
                                       --file NAME.sii when the car has several engines and the like
  use <car> <setup name>|factory       which setup is in use
  zones <car> auto | GREEN YELLOW RED  rev counter: calculated or by hand
  export <car>                         everything about the car as text, to keep in a file
  apply <file.json>                    brings an exported file back
  presets                              setups that belong to no car
  preset <car> <name>                  saves the setup in use as a preset
  take <car> <preset name> [part ...]  makes a new setup of the car from a preset, only the given parts
  install [car]                        writes the mod for the game; the physics comes from this car
Options: --data FOLDER, --mods FOLDER (instead of the game's), --demo
)";
fs::path g_root, g_data;
std::vector<fs::path> g_mods;
Json g_all, g_config;

Json load(const fs::path& p) { Json j = Json::parse(readFile(p).value_or("{}"), nullptr, false); if (!j.is_object()) throw std::runtime_error("Broken file " + pathUtf8(p)); return j; }
void save() { if (!writeFileAtomic(g_root / "garage.json", g_all.dump(2))) throw std::runtime_error("Could not write garage.json"); }
void print(const Json& j) { std::cout << j.dump(2, ' ', false, Json::error_handler_t::replace) << "\n"; }
std::string fileName(const Part& p) { return p.file.substr(p.file.rfind('/') + 1); }
Json entry(const std::string& car) { return g_all.value("cars", Json::object()).value(car, Json{{"active", ""}, {"setups", Json::array()}}); }
void put(const std::string& car, const Json& e) { Json n = checkedEntry(e); keepHistory(entry(car), n, "car.exe", nowIso()); g_all["cars"][car] = n; save(); }
const Car& find(const Garage& g, const std::string& id) {
    if (const auto it = g.cars().find(id); it != g.cars().end()) return it->second;
    std::string known; for (const auto& [k, c] : g.cars()) known += " " + k;
    throw std::runtime_error("No car \"" + id + "\". Found:" + known);
}
const std::vector<Part>& partsOf(const Car& c, const std::string& part) {
    if (part == "engine") return c.engines;
    if (part == "transmission") return c.transmissions;
    if (part == "chassis") return c.chassis;
    throw std::runtime_error("Unknown part " + part);
}

Json show(const Garage& g, const Car& c) {
    const Json active = activeValues(g_all, c.id), e = entry(c.id);
    Json out{{"id", c.id}, {"name", c.name}, {"package", c.package}, {"setup", "factory"}, {"setups", Json::array()}, {"warnings", Json::array()}};
    for (const Json& s : e["setups"]) { out["setups"].push_back(s["name"]); if (s["id"] == e["active"]) out["setup"] = s["name"]; }
    const auto warn = [&](const std::string& t) { out["warnings"].push_back(t); };
    for (const char* part : {"engine", "transmission", "chassis"}) for (const Part& p : partsOf(c, part)) {
        Json j{{"file", fileName(p)}, {"name", p.name}, {"source", p.source}};
        const Json changed = active.value(std::string(part) + "/" + fileName(p), Json::object());
        if (!p.readable) { j["readable"] = false; warn(fileName(p) + " is encoded, its values are unknown"); }
        else { j["factory"] = p.values; if (!changed.empty()) j["changed"] = changed; }
        Json now = p.values; now.update(changed);
        if (p.readable && std::string(part) == "engine") {
            j["zones"] = autoZones(c, p, g_all);
            const double limit = now.value("rpm_limit", 0.0);
            double last = 0; if (now.contains("torque_curve")) for (const Json& q : now["torque_curve"]) last = std::max(last, q[0].get<double>());
            if (!limit) warn(fileName(p) + " has no rpm_limit"); else if (last && last < limit * .9) warn(fileName(p) + ": the torque curve ends at " + std::to_string(int(last)) + ", the limiter is at " + std::to_string(int(limit)));
        }
        out[part].push_back(j);
    }
    const Json own = ownZones(g_all, c.id);
    out["zones"] = own.empty() ? Json("auto") : own;
    if (const auto& p = g.physics()) { out["physics"] = {{"source", p->source}, {"factory", p->values}}; if (active.contains("physics")) out["physics"]["changed"] = active["physics"]; }
    return out;
}

void set(const Garage& g, const std::string& id, const std::vector<std::string>& changes, const std::string& setup, const std::string& file) {
    const Car& c = find(g, id);
    Json e = entry(id);
    Json* s = nullptr;
    for (Json& x : e["setups"]) if (setup.empty() ? x["id"] == e["active"] : x["name"] == setup) s = &x;
    if (!s) { e["setups"].push_back({{"id", newId()}, {"name", setup.empty() ? "Setup" : setup}, {"values", Json::object()}}); s = &e["setups"].back(); }
    e["active"] = (*s)["id"];
    for (const std::string& t : changes) {
        const size_t dot = t.find('.'), eq = t.find('=');
        if (dot == std::string::npos || eq == std::string::npos || dot > eq) throw std::runtime_error("Expected part.key=value, got " + t);
        const std::string part = t.substr(0, dot), key = t.substr(dot + 1, eq - dot - 1), text = t.substr(eq + 1);
        std::string where = part;
        if (part != "physics") {
            const Part* found = nullptr; int fits = 0;
            for (const Part& p : partsOf(c, part)) if (p.readable && (file.empty() || fileName(p) == file)) { found = &p; ++fits; }
            if (!found) throw std::runtime_error("No readable " + part + (file.empty() ? "" : " " + file));
            if (fits > 1) throw std::runtime_error("The car has several of " + part + ": choose with --file");
            where += "/" + fileName(*found);
        }
        Json& values = (*s)["values"][where];
        if (text == "factory") values.erase(key);
        else { const Json v = Json::parse(text, nullptr, false); if (v.is_discarded()) throw std::runtime_error("Not a value: " + text); values[key] = v; }
        if (values.is_null() || values.empty()) (*s)["values"].erase(where);
    }
    put(id, e);
    print(show(g, c));
}

int run(std::vector<std::string> a) {
    std::string setup, file;
    bool demo = false;
    std::vector<std::string> words;
    for (size_t i = 0; i < a.size(); ++i) {
        const auto next = [&] { if (++i >= a.size()) throw std::runtime_error("A value is missing after " + a[i - 1]); return a[i]; };
        if (a[i] == "--data") g_data = pathFromUtf8(next()); else if (a[i] == "--mods") g_mods.push_back(pathFromUtf8(next()));
        else if (a[i] == "--setup") setup = next(); else if (a[i] == "--file") file = next(); else if (a[i] == "--demo") demo = true;
        else words.push_back(a[i]);
    }
    if (words.empty()) { std::fputs(kHelp, stderr); return 2; }
    if (g_data.empty()) { 
#ifdef _WIN32
        const char* local = std::getenv("LOCALAPPDATA"); g_data = fs::path(local ? local : ".") / "PitWall-ETS2";
#else
        const char* own = std::getenv("XDG_DATA_HOME"); const char* home = std::getenv("HOME");
        g_data = own && *own ? fs::path(own) / "PitWall-ETS2" : fs::path(home ? home : ".") / ".local/share/PitWall-ETS2";
#endif
    }
    g_root = demo ? g_data / "demo" : g_data;
    g_config = load(g_data / "config.json"); g_all = load(g_root / "garage.json");
    if (g_mods.empty()) {
        g_mods = {demo ? g_root / "mod" : game::documents() / "mod"};
        if (!demo) for (const Json& f : g_config.value("modFolders", Json::array())) g_mods.push_back(pathFromUtf8(f));
    }
    const std::string cmd = words[0];
    const auto need = [&](size_t n) { if (words.size() < n + 1) throw std::runtime_error("Not enough words, see car.exe without arguments"); };
    if (cmd == "fields") {
        static constexpr const char* kinds[] = {"number", "true or false", "[from, to]", "list of numbers", "[[rpm, share of torque], ...]"};
        Json out = Json::array(); for (const Field& f : setupFields()) out.push_back({{"field", std::string(f.part) + "." + f.key}, {"value", kinds[int(f.kind)]}, {"min", f.min}, {"max", f.max}});
        print(out); return 0;
    }
    if (cmd == "use") {
        need(2); Json e = entry(words[1]); std::string id;
        for (const Json& s : e["setups"]) if (s["name"] == words[2]) id = s["id"];
        if (id.empty() && words[2] != "factory") throw std::runtime_error("No setup \"" + words[2] + "\"");
        e["active"] = id; put(words[1], e); print(e); return 0;
    }
    if (cmd == "zones") {
        need(2); Json e = entry(words[1]);
        if (words[2] == "auto") e.erase("zones"); else { need(4); e["zones"] = {std::stod(words[2]), std::stod(words[3]), std::stod(words[4])}; }
        put(words[1], e); print(e); return 0;
    }
    if (cmd == "export") { need(1); Json e = entry(words[1]); e["car"] = words[1]; print(e); return 0; }
    if (cmd == "apply") { need(1); const Json e = load(pathFromUtf8(words[1])); put(e.at("car"), e); print(entry(e["car"])); return 0; }

    Garage g; g.scan(g_mods, demo ? fs::path() : pathFromUtf8(g_config.value("gamePath", "")));
    const fs::path mod = g_mods.front() / Garage::kPackage;
    if (cmd == "list") {
        Json cars = Json::array();
        for (const auto& [id, c] : g.cars()) { const Json s = show(g, c); cars.push_back({{"id", id}, {"name", c.name}, {"package", c.package}, {"setup", s["setup"]}, {"setups", s["setups"]}, {"zones", s["zones"]}, {"warnings", s["warnings"]}}); }
        const std::string want = setupPackage(g, g_all); const auto now = readFile(mod);
        print({{"cars", cars}, {"unreadable", g.unreadable()}, {"installed", want.empty() ? !now : now && *now == want}}); return 0;
    }
    if (cmd == "show") { need(1); print(show(g, find(g, words[1]))); return 0; }
    if (cmd == "set") { need(2); set(g, words[1], {words.begin() + 2, words.end()}, setup, file); return 0; }
    if (cmd == "presets") { print(g_all.value("presets", Json::array())); return 0; }
    if (cmd == "preset") {
        need(2); const Car& c = find(g, words[1]); const Json v = activeValues(g_all, c.id);
        if (v.empty()) throw std::runtime_error("The car has no setup in use, or it changes nothing");
        const Json p{{"id", newId()}, {"name", words[2]}, {"from", c.name}, {"by", "car.exe"}, {"at", nowIso()}, {"values", presetValues(v)}};
        g_all["presets"].push_back(p); save(); print(p); return 0;
    }
    if (cmd == "take") {
        need(2); const Car& c = find(g, words[1]); Json missing, e = entry(c.id); const Json* preset = nullptr;
        const Json all = g_all.value("presets", Json::array()); for (const Json& p : all) if (p["name"] == words[2]) preset = &p;
        if (!preset) throw std::runtime_error("No preset \"" + words[2] + "\"");
        const std::vector<std::string> parts = words.size() > 3 ? std::vector<std::string>(words.begin() + 3, words.end()) : std::vector<std::string>{"engine", "transmission", "chassis", "physics"};
        const std::string id = newId(); e["setups"].push_back({{"id", id}, {"name", words[2]}, {"values", presetFor((*preset)["values"], g, c, parts, missing)}}); e["active"] = id;
        put(c.id, e); Json out = show(g, c); out["missing"] = missing; print(out); return 0;
    }
    if (cmd == "install") {
        if (!demo && game::isRunning()) throw std::runtime_error("Close the game first: it reads setups only when it starts");
        if (words.size() > 1) { find(g, words[1]); g_all["physicsCar"] = words[1]; }
        const std::string data = setupPackage(g, g_all); std::error_code ec;
        if (!fs::is_directory(g_mods.front(), ec)) throw std::runtime_error("No mod folder " + pathUtf8(g_mods.front()));
        if (data.empty() ? (fs::remove(mod, ec), bool(ec)) : !writeFileAtomic(mod, data)) throw std::runtime_error("Could not write " + pathUtf8(mod));
        save(); print({{"file", pathUtf8(mod)}, {"written", !data.empty()}}); return 0;
    }
    throw std::runtime_error("Unknown command " + cmd);
}
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
#else
int main(int argc, char** argv) {
#endif
    std::vector<std::string> a;
    for (int i = 1; i < argc; ++i) a.push_back(pathUtf8(fs::path(argv[i])));
    try { return run(a); } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; }
}
