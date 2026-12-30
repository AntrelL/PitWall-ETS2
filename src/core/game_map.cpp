#include "game_map.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include "sii.h"

namespace pitwall {
namespace {
constexpr uint32_t kMapFormat = 907;                 // game 1.59 to 1.62
constexpr float kLane = 4.5f;                        // m

// Reads forward and never beyond the end. A wrong count ends in an exception, not in a crash.
class Reader {
public:
    explicit Reader(const std::string& d) : d_(d) {}
    template <class T> T get() { T v; std::memcpy(&v, need(sizeof v), sizeof v); return v; }
    template <class T> T peek(size_t ahead) { const size_t was = at_; skip(ahead); const T v = get<T>(); at_ = was; return v; }
    void skip(uint64_t n) { need(n); }
    uint32_t count(size_t each) {                    // of records that must still fit into the file
        const uint32_t n = get<uint32_t>();
        if (uint64_t(n) * each > d_.size() - at_) throw std::runtime_error("count");
        return n;
    }
    void list(size_t each) { const uint32_t n = count(each); skip(uint64_t(n) * each); }
    void seek(size_t to) { if (to > d_.size()) throw std::runtime_error("offset"); at_ = to; }
    size_t left() const { return d_.size() - at_; }
private:
    const char* need(uint64_t n) { if (n > d_.size() - at_) throw std::runtime_error("end"); const char* p = d_.data() + at_; at_ += size_t(n); return p; }
    const std::string& d_;
    size_t at_ = 0;
};

void text(Reader& r) { const uint64_t n = r.get<uint64_t>(); r.skip(n); }

void quads(Reader& r) {
    r.skip(uint64_t(r.get<uint16_t>()) * 10); r.skip(uint64_t(r.get<uint16_t>()) * 4); r.skip(4);
    r.list(4); r.list(16); r.list(16);
}

// Skips an item that is not a road. Everything has to be understood, the items have no length of their own.
void skipItem(Reader& r, uint32_t type) {
    switch (type) {
        case 1: r.skip(0xEE); r.list(20); quads(r); quads(r); r.skip(32); break;                                  // terrain
        case 2: r.skip(0x2C); r.list(4); break;                                                                    // buildings
        case 5: r.skip(0x18); r.list(8); r.skip(0x24); break;                                                      // model
        case 6: r.skip(32); r.list(12); break;                                                                     // company
        case 7: case 35: r.skip(16); r.list(8); break;                                                             // service, fuel pump
        case 8: r.list(8); break;                                                                                  // cut plane
        case 18: r.skip(16); break;                                                                                // map overlay
        case 22: r.skip(28); r.list(8); break;                                                                     // garage
        case 34: {                                                                                                 // trigger
            r.list(8);
            const uint32_t nodes = r.count(8); r.skip(uint64_t(nodes) * 8);
            for (uint32_t n = r.count(12); n--;) {
                r.skip(8);
                const int32_t values = r.get<int32_t>();
                if (values < 0) continue;
                r.skip(uint64_t(values) * 4);
                for (uint32_t k = r.count(8); k--;) text(r);
                r.list(8); r.skip(8);
            }
            if (nodes == 1) r.skip(4);
            break;
        }
        case 36: {                                                                                                 // sign
            r.skip(32); r.skip(uint64_t(r.get<uint8_t>()) * 24);
            const uint64_t name = r.get<uint64_t>();
            if (!name) break;
            r.skip(name);
            for (uint32_t n = r.count(9); n--;) { r.skip(8); const uint8_t f = r.get<uint8_t>(); if (f & 1) r.skip(2); if (f & 2) r.skip(8); }
            for (uint32_t n = r.count(16); n--;) {
                r.skip(12);
                for (uint32_t k = r.count(7); k--;) {
                    const uint16_t kind = r.get<uint16_t>(); r.skip(4);
                    if (kind == 5) text(r); else r.skip(kind == 6 ? 8 : kind == 1 ? 1 : 4);
                }
            }
            break;
        }
        case 37: r.skip(24); break;                                                                                // bus stop
        case 38: r.list(8); r.list(8); r.skip(12); break;                                                          // traffic rule
        case 39: r.skip(0xF1); r.list(20); quads(r); break;                                                        // bezier patch
        case 41: r.list(8); r.skip(8); r.list(28); r.list(16); r.list(8); break;                                   // trajectory
        case 42: r.list(8); r.skip(4); break;                                                                      // map area
        case 44: {                                                                                                 // curve
            r.skip(36);
            for (uint32_t mask = r.get<uint32_t>(); mask; mask &= mask - 1) { r.skip(0x4C); r.list(4); r.skip(20); }
            break;
        }
        case 46: {                                                                                                 // cutscene
            r.list(8); r.skip(8);
            for (uint32_t n = r.count(12); n--;) { r.list(4); for (uint32_t k = r.count(8); k--;) text(r); r.list(8); r.skip(8); }
            break;
        }
        case 48: r.skip(16); r.list(8); break;                                                                     // visibility area
        default: throw std::runtime_error("item " + std::to_string(type));
    }
}
}

uint64_t scsToken(const std::string& s) {
    static const std::string abc = "0123456789abcdefghijklmnopqrstuvwxyz_";
    uint64_t v = 0;
    for (size_t i = s.size(); i--;) { const char c = s[i] >= 'A' && s[i] <= 'Z' ? char(s[i] + 32) : s[i]; const size_t k = abc.find(c); v = v * 38 + (k == std::string::npos ? 0 : k + 1); }
    return v;
}

std::optional<MapSector> MapSector::parse(const std::string& data) try {
    Reader r(data);
    if (r.get<uint32_t>() != kMapFormat) return std::nullopt;
    r.skip(12);
    MapSector s;
    for (uint32_t n = r.count(0x39); n--;) {
        const uint32_t type = r.get<uint32_t>();
        r.skip(0x30);                                                    // id and the box around it
        std::array<uint8_t, 5> flags{}; for (auto& f : flags) f = r.get<uint8_t>();
        if (type == 3) {
            Road q{};
            q.hidden = flags[3] & 2; q.left = flags[1] & 0x80;
            r.skip(1); q.guard = r.get<uint8_t>(); r.skip(2);           // nine bytes of flags here
            q.look = r.get<uint64_t>(); r.skip(0xB4);
            q.a = r.get<uint64_t>(); q.b = r.get<uint64_t>(); r.skip(4);
            s.roads.push_back(q);
        } else if (type == 4) {
            Prefab p{};
            p.guard = flags[1]; p.hidden = flags[2] & 2;
            p.model = r.get<uint64_t>(); r.skip(8); r.list(8);
            for (uint32_t k = r.count(8); k--;) p.nodes.push_back(r.get<uint64_t>());
            r.list(8); r.skip(8);
            p.origin = r.get<uint8_t>(); r.skip(1 + p.nodes.size() * 12 + 8);
            s.prefabs.push_back(std::move(p));
        } else if (type == 12) {
            City q{};
            q.hidden = flags[0] & 1;
            q.city = r.get<uint64_t>(); q.width = r.get<float>(); q.height = r.get<float>(); q.node = r.get<uint64_t>();
            s.cities.push_back(q);
        } else if (type == 19) {
            Ferry q{};
            q.port = r.get<uint64_t>(); r.skip(8); q.node = r.get<uint64_t>(); r.skip(12);
            s.ferries.push_back(q);
        } else skipItem(r, type);
    }
    for (uint32_t n = r.count(56); n--;) {
        Node q{};
        q.id = r.get<uint64_t>();
        q.x = float(r.get<int32_t>()) / 256; q.y = float(r.get<int32_t>()) / 256; q.z = float(r.get<int32_t>()) / 256;
        const float w = r.get<float>(); r.skip(4); const float y = r.get<float>(); r.skip(4 + 20);
        q.heading = wrapTurn(std::atan2(double(y), double(w)) / kPi);
        s.nodes.push_back(q);
    }
    r.list(8);
    if (r.left()) return std::nullopt;                                   // something was understood wrongly
    return s;
} catch (const std::exception&) { return std::nullopt; }

std::optional<PrefabPlan> PrefabPlan::parse(const std::string& data) try {
    Reader r(data);
    const uint32_t version = r.get<uint32_t>();
    if (version < 0x15) return std::nullopt;
    const uint32_t nodes = r.get<uint32_t>();
    r.seek(0x20); const uint32_t points = r.get<uint32_t>();
    const size_t table = version > 0x15 ? 0x30 : 0x2C;                   // offsets of the blocks
    r.seek(table); const uint32_t nodesAt = r.get<uint32_t>();
    r.seek(table + 0x20); const uint32_t pointsAt = r.get<uint32_t>();
    if (nodes > 64 || points > 4096) return std::nullopt;
    PrefabPlan p;
    for (uint32_t i = 0; i < nodes; ++i) {
        r.seek(size_t(nodesAt) + size_t(i) * 0x68 + 0x10);
        Node n{}; n.x = r.get<float>(); r.skip(4); n.z = r.get<float>(); n.dx = r.get<float>(); r.skip(4); n.dz = r.get<float>();
        p.nodes.push_back(n);
    }
    static constexpr int lanes[16] = {1, 2, 4, 6, 8, 5, 7, 1, 3, 1, 1, 1, 1, -1, -2, 1};
    for (uint32_t i = 0; i < points; ++i) {
        r.seek(size_t(pointsAt) + size_t(i) * 0x30 + 1);
        Point q{}; q.lanes = lanes[r.get<uint8_t>() & 15];
        r.skip(6); q.x = r.get<float>(); q.y = r.get<float>(); q.z = r.get<float>();
        std::array<int32_t, 6> next{}; for (auto& k : next) k = r.get<int32_t>();
        const uint32_t n = std::min(r.get<uint32_t>(), 6u);
        for (uint32_t k = 0; k < n; ++k) if (next[k] >= 0 && uint32_t(next[k]) < points) q.next.push_back(next[k]);
        p.points.push_back(std::move(q));
    }
    return p;
} catch (const std::exception&) { return std::nullopt; }
}

namespace pitwall {
namespace {
struct Look { float width = 0; bool forward = false, back = false; uint8_t speed = 0; };
struct Crossing { uint64_t from, to; int minutes = 0; std::vector<Vec2> way; };

// Speeds of the kinds of road, m/s. Only their relation matters: it decides which way is the fastest.
uint8_t speedOf(const std::string& lane) {
    if (lane.find(".motorway") != std::string::npos) return 36;
    if (lane.find(".expressway") != std::string::npos) return 28;
    if (lane.find(".narrow") != std::string::npos || lane.find(".single_track") != std::string::npos || lane.find("slow_road") != std::string::npos || lane.find(".dust") != std::string::npos) return 14;
    return 22;
}

// "name : value" lines of the definitions. The files are large and regular, a full parser would only be slower.
template <class F> void eachLine(const std::string& text, F f) {
    for (size_t a = 0; a < text.size();) {
        size_t b = text.find('\n', a); if (b == std::string::npos) b = text.size();
        std::string line = text.substr(a, b - a); a = b + 1;
        if (const size_t c = line.find_first_of("#\r"); c != std::string::npos) line.erase(c);
        const auto trim = [](std::string v) { const size_t i = v.find_first_not_of(" \t\""), j = v.find_last_not_of(" \t\"{"); return i == std::string::npos || j == std::string::npos || j < i ? std::string() : v.substr(i, j - i + 1); };
        const bool ends = line.find('}') != std::string::npos;
        const size_t c = line.find(':');
        std::string name, value;
        if (c != std::string::npos) { name = trim(line.substr(0, c)); value = trim(line.substr(c + 1)); if (const size_t k = name.find('['); k != std::string::npos) name.erase(k); }
        f(name, value, ends);
    }
}
std::string afterDot(const std::string& s) { const size_t k = s.find('.'); return k == std::string::npos ? s : s.substr(k + 1); }

// Which DLC an item belongs to; the numbers are fixed in the game. Empty: always there. "-": never released.
bool guardOpen(uint8_t guard, const std::set<std::string>& dlc) {
    static const std::vector<std::vector<const char*>> need = {
        {}, {"east"}, {"north"}, {"fr"}, {"it"}, {"fr", "it"}, {"balt"}, {"balt", "east"}, {"balt", "north"}, {"balkan_e"}, {"balkan_e", "east"}, {"iberia"}, {"iberia", "fr"},
        {"-"}, {"-"}, {"krone"}, {"balkan_w"}, {"balkan_w", "east"}, {"balkan_w", "balkan_e"}, {"feldbinder"}, {"greece"}, {"greece", "balkan_e"}, {"greece", "balkan_w"},
        {"polar"}, {"polar", "balt"}, {"polar", "north"}, {"iceland"}, {"iceland", "polar"}};
    if (guard >= need.size()) return true;
    for (const char* n : need[guard]) if (!dlc.contains(n)) return false;
    return true;
}
std::vector<fs::path> packages(const fs::path& game) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(game, ec), end; !ec && it != end; it.increment(ec)) if (it->path().extension() == ".scs") out.push_back(it->path());
    std::sort(out.begin(), out.end());
    return out;
}
}

Vec2 GameRoads::at(const Road& r, double t) const {
    const Node &a = nodes[r.a], &b = nodes[r.b];
    const double t2 = t * t, t3 = t2 * t, ha = 2 * t3 - 3 * t2 + 1, hb = 1 - ha, ka = t3 - 2 * t2 + t, kb = t3 - t2;
    return {ha * a.x + hb * b.x + ka * r.ax + kb * r.bx, ha * a.z + hb * b.z + ka * r.az + kb * r.bz};
}
double GameRoads::length(const Road& r) const {
    if (r.flags & (kJunction | kFerry)) return pitwall::length(at(r, 1) - at(r, 0));
    double sum = 0; Vec2 was = at(r, 0);
    for (int i = 1; i <= 8; ++i) { const Vec2 p = at(r, i / 8.0); sum += pitwall::length(p - was); was = p; }
    return sum;
}

namespace {
// Of every node: metres of road that hang together with it. Yards and scenery are islands of their own.
std::vector<double> networks(const GameRoads& g) {
    std::vector<uint32_t> group(g.nodes.size());
    for (uint32_t i = 0; i < group.size(); ++i) group[i] = i;
    const auto root = [&](uint32_t n) { while (group[n] != n) n = group[n] = group[group[n]]; return n; };
    std::vector<double> sum(group.size()), out(group.size());
    for (const auto& r : g.roads) group[root(r.a)] = root(r.b);
    for (const auto& r : g.roads) sum[root(r.a)] += g.length(r);
    for (uint32_t i = 0; i < out.size(); ++i) out[i] = sum[root(i)];
    return out;
}

// Between the ports along the points of the definition, both ways. The port itself stands beside the road and is tied to the nearest one.
void addFerries(GameRoads& out, const std::vector<MapSector>& sectors, const std::vector<Crossing>& crossings, const std::unordered_map<uint64_t, const MapSector::Node*>& known) {
    const std::vector<double> total = networks(out);
    const auto piece = [&](uint32_t a, uint32_t b, double seconds) {
        const auto &m = out.nodes[a], &n = out.nodes[b];
        const float x = n.x - m.x, z = n.z - m.z;
        out.roads.push_back({a, b, x, z, x, z, kLane, uint8_t(GameRoads::kFerry | GameRoads::kForward | GameRoads::kBack), 0, uint16_t(std::clamp(seconds, 1.0, 65000.0))});
    };
    std::unordered_map<uint64_t, uint32_t> port;
    const size_t roads = out.nodes.size();
    for (const auto& s : sectors) for (const auto& f : s.ferries) {
        const auto k = known.find(f.node);
        if (k == known.end() || port.contains(f.port)) continue;
        double best = 400; uint32_t to = 0;
        for (uint32_t i = 0; i < roads; ++i) if (const double d = std::hypot(double(out.nodes[i].x) - k->second->x, double(out.nodes[i].z) - k->second->z); d < best && total[i] > 600) { best = d; to = i; }
        if (best >= 400) continue;                                                   // on a part of the map that is not there
        port[f.port] = uint32_t(out.nodes.size());
        out.nodes.push_back({k->second->x, k->second->y, k->second->z});
        piece(to, port[f.port], 60);
    }
    std::set<std::pair<uint64_t, uint64_t>> done;
    for (const Crossing& c : crossings) {
        const auto a = port.find(c.from), b = port.find(c.to);
        if (a == port.end() || b == port.end() || !done.insert(std::minmax(c.from, c.to)).second) continue;
        std::vector<uint32_t> stops{a->second};
        for (const Vec2& p : c.way) { stops.push_back(uint32_t(out.nodes.size())); out.nodes.push_back({float(p.x), 0, float(p.z)}); }
        stops.push_back(b->second);
        double sum = 0;
        std::vector<double> each;
        for (size_t i = 0; i + 1 < stops.size(); ++i) { const auto &m = out.nodes[stops[i]], &n = out.nodes[stops[i + 1]]; each.push_back(std::hypot(double(n.x) - m.x, double(n.z) - m.z)); sum += each.back(); }
        // The clock of the game runs 19 times faster on the map.
        for (size_t i = 0; i < each.size(); ++i) piece(stops[i], stops[i + 1], c.minutes * 60 / 19.0 * (sum > 0 ? each[i] / sum : 1));
    }
}
}

std::optional<GameRoads> readGameRoads(const fs::path& game, const std::vector<fs::path>& mods, const std::atomic<bool>& stop) {
    std::vector<std::unique_ptr<Archive>> open;
    std::set<std::string> dlc;
    // The strongest first: of two files with the same name only the first one is read, as in the game.
    for (size_t i = mods.size(); i--;) if (auto a = Archive::open(mods[i])) open.push_back(std::move(a));
    for (const fs::path& p : packages(game)) {
        if (stop) return std::nullopt;
        if (const std::string n = pathUtf8(p.stem()); n.starts_with("dlc_")) dlc.insert(n.substr(4));
        if (auto a = Archive::open(p)) open.push_back(std::move(a));
    }
    GameRoads out;
    std::unordered_map<uint64_t, Look> looks;
    std::unordered_map<uint64_t, std::string> plans;                                 // model to file
    std::vector<MapSector> sectors;
    std::unordered_map<uint64_t, GameRoads::City> towns;
    std::vector<Crossing> crossings;
    std::set<std::string> seen;
    const auto fresh = [&](const std::string& path) { return seen.insert(path).second; };
    for (const auto& a : open) {
        for (const auto& e : a->list("def/world")) {
            const bool isLook = e.name.starts_with("road_look"), isPrefab = e.name.starts_with("prefab.");
            if ((!isLook && !isPrefab) || !fresh("def/world/" + e.name)) continue;
            const auto text = a->read("def/world/" + e.name);
            if (!text) continue;
            std::string unit, desc; Look look; float offset = 0; int lanes = 0;
            eachLine(*text, [&](const std::string& name, const std::string& v, bool ends) {
                if (name == "road_look" || name == "prefab_model") { unit = afterDot(v); desc.clear(); look = {}; offset = 0; lanes = 0; }
                else if (name == "prefab_desc") desc = v.starts_with("/") ? v.substr(1) : v;
                else if (name == "road_offset") offset = std::strtof(v.c_str(), nullptr);
                else if ((name == "lanes_left" || name == "lanes_right") && v.find(".rail.") == std::string::npos && v.find("no_vehicles") == std::string::npos) { ++lanes; (name == "lanes_left" ? look.back : look.forward) = true; look.speed = std::max(look.speed, speedOf(v)); }
                if (!ends || unit.empty()) return;
                if (isLook) { look.width = lanes ? lanes * kLane + std::max(0.f, offset) : 0; looks.insert({scsToken(unit), look}); }
                else if (!desc.empty()) plans.insert({scsToken(unit), desc});
                unit.clear();
            });
        }
        for (const auto& e : a->list("def/city")) if (const auto text = e.folder || !fresh("def/city/" + e.name) ? std::nullopt : a->read("def/city/" + e.name)) {
            std::string unit, name;
            const auto lower = [](std::string v) { for (char& c : v) if (c >= 'A' && c <= 'Z') c = char(c + 32); return v; };
            eachLine(*text, [&](const std::string& key, const std::string& v, bool) {
                if (key == "city_data") { unit = afterDot(v); name.clear(); }
                else if (key == "city_name") name = v;
                else if (key == "country" && !unit.empty() && !name.empty()) { towns.insert({scsToken(unit), {name, lower(v), 0, 0}}); unit.clear(); }
            });
        }
        for (const auto& e : a->list("def/ferry/connection")) if (const auto text = e.folder || !fresh("def/ferry/connection/" + e.name) ? std::nullopt : a->read("def/ferry/connection/" + e.name)) {
            Crossing c{};
            eachLine(*text, [&](const std::string& key, const std::string& v, bool ends) {
                if (key == "ferry_connection") {                                     // "conn.calais.dover"
                    const std::string both = afterDot(v); const size_t dot = both.find('.');
                    c = {scsToken(both.substr(0, dot)), dot == std::string::npos ? 0 : scsToken(both.substr(dot + 1)), 0, {}};
                } else if (key == "time") c.minutes = std::clamp(std::atoi(v.c_str()), 0, 10000);
                else if (float x, y, z; key == "connection_positions" && std::sscanf(v.c_str(), "(%f, %f, %f)", &x, &y, &z) == 3) c.way.push_back({x / 256, z / 256});     // the unit of the map files
                if (ends && c.from && c.to) { crossings.push_back(c); c = {}; }
            });
        }
        for (const auto& e : a->list("map/europe")) {
            if (stop) return std::nullopt;
            if (!e.name.ends_with(".base") || seen.contains("map/europe/" + e.name)) continue;
            const auto data = a->read("map/europe/" + e.name);
            if (auto s = data ? MapSector::parse(*data) : std::nullopt) { sectors.push_back(std::move(*s)); seen.insert("map/europe/" + e.name); ++out.sectors; } else ++out.badSectors;
        }
    }
    if (sectors.empty()) return std::nullopt;

    std::unordered_map<uint64_t, const MapSector::Node*> known;
    for (const auto& s : sectors) for (const auto& n : s.nodes) known.insert({n.id, &n});
    std::unordered_map<uint64_t, uint32_t> index;
    std::unordered_map<uint64_t, float> widths;                                      // of the widest road that ends in a node
    std::unordered_map<uint64_t, uint8_t> speeds;                                    // of the fastest road there
    const auto use = [&](uint64_t id) -> int64_t {
        const auto k = known.find(id);
        if (k == known.end()) return -1;
        const auto [it, added] = index.insert({id, uint32_t(out.nodes.size())});
        if (added) out.nodes.push_back({k->second->x, k->second->y, k->second->z});
        return it->second;
    };
    for (const auto& s : sectors) for (const auto& r : s.roads) {
        if (r.hidden || !guardOpen(r.guard, dlc)) continue;
        const auto look = looks.find(r.look);
        if (look == looks.end()) { ++out.unknownLooks; continue; }
        if (look->second.width <= 0) continue;                                       // rails, footpaths
        const int64_t a = use(r.a), b = use(r.b);
        if (a < 0 || b < 0 || a == b) continue;
        const auto &p = out.nodes[size_t(a)], &q = out.nodes[size_t(b)];
        const double len = std::hypot(double(q.x) - p.x, double(q.z) - p.z);
        // The lanes on the right lead from a to b, where people drive on the left it is the other way round.
        const uint8_t way = uint8_t((look->second.forward ? r.left ? GameRoads::kBack : GameRoads::kForward : 0) | (look->second.back ? r.left ? GameRoads::kForward : GameRoads::kBack : 0));
        const Vec2 da = headingToDir(known[r.a]->heading) * len, db = headingToDir(known[r.b]->heading) * len;
        out.roads.push_back({uint32_t(a), uint32_t(b), float(da.x), float(da.z), float(db.x), float(db.z), look->second.width, way, look->second.speed, 0});
        for (const uint64_t id : {r.a, r.b}) { widths[id] = std::max(widths[id], look->second.width); speeds[id] = std::max(speeds[id], look->second.speed); }
    }

    std::unordered_map<uint64_t, std::optional<PrefabPlan>> loaded;
    const auto plan = [&](uint64_t model) -> const PrefabPlan* {
        const auto [it, added] = loaded.insert({model, std::nullopt});
        if (added) if (const auto file = plans.find(model); file != plans.end()) for (const auto& a : open) if (const auto d = a->read(file->second)) { it->second = PrefabPlan::parse(*d); break; }
        return it->second ? &*it->second : nullptr;
    };
    for (const auto& s : sectors) for (const auto& p : s.prefabs) {
        if (stop) return std::nullopt;
        if (p.hidden || p.nodes.empty() || !guardOpen(p.guard, dlc)) continue;
        const PrefabPlan* f = plan(p.model);
        if (!f) { ++out.unknownPrefabs; continue; }
        const auto first = known.find(p.nodes[0]);
        if (p.origin >= f->nodes.size() || first == known.end()) continue;
        // The first node of the item is the node "origin" of the plan: turn and move the plan so that they meet.
        const PrefabPlan::Node& o = f->nodes[p.origin];
        const Vec2 dir = headingToDir(first->second->heading);
        const double turn = std::atan2(dir.z, dir.x) - std::atan2(double(o.dz), double(o.dx)), c = std::cos(turn), k = std::sin(turn);
        const auto place = [&](double x, double z) { x -= o.x; z -= o.z; return Vec2{first->second->x + x * c - z * k, first->second->z + x * k + z * c}; };
        std::vector<int64_t> made(f->points.size(), -1);
        std::vector<Vec2> spots(f->points.size());
        const auto point = [&](size_t i) { if (made[i] < 0) { made[i] = int64_t(out.nodes.size()); out.nodes.push_back({float(spots[i].x), first->second->y + f->points[i].y, float(spots[i].z)}); } return uint32_t(made[i]); };
        for (size_t i = 0; i < f->points.size(); ++i) spots[i] = place(f->points[i].x, f->points[i].z);
        float usual = 0;
        for (const uint64_t id : p.nodes) if (const auto w = widths.find(id); w != widths.end()) usual = usual > 0 ? std::min(usual, w->second) : w->second;
        if (usual <= 0) usual = 2 * kLane;
        // Through a junction of a motorway it goes nearly as fast as on it, in a town one has to turn and wait.
        uint8_t through = 0;
        for (const uint64_t id : p.nodes) if (const auto v = speeds.find(id); v != speeds.end()) through = std::max(through, v->second);
        through = uint8_t(through >= 28 ? through * 0.8 : 11);
        const auto line = [&](uint32_t a, uint32_t b, float w) {
            const auto &m = out.nodes[a], &n = out.nodes[b];
            const float x = n.x - m.x, z = n.z - m.z;
            out.roads.push_back({a, b, x, z, x, z, w, uint8_t(GameRoads::kJunction | GameRoads::kForward | GameRoads::kBack), through, 0});
        };
        bool any = false;
        for (size_t i = 0; i < f->points.size(); ++i) if (f->points[i].lanes != -1) for (const int j : f->points[i].next) {
            const auto& q = f->points[size_t(j)];
            // Both ends name each other; take the pair once, also when only one of them does.
            if (q.lanes == -1 || size_t(j) == i || (size_t(j) < i && std::find(q.next.begin(), q.next.end(), int(i)) != q.next.end())) continue;
            const int lanes = std::max(f->points[i].lanes, q.lanes);
            line(point(i), point(size_t(j)), lanes > 0 ? lanes * kLane : usual);
            any = true;
        }
        if (!any) continue;                                                          // only areas: a yard, a building
        // Parts of the plan that do not touch: the two carriageways of a motorway, a road under a bridge.
        std::vector<int> part(spots.size(), -1);
        int parts = 0;
        for (size_t i = 0; i < spots.size(); ++i) if (made[i] >= 0 && part[i] < 0) {
            std::vector<size_t> todo{i}; part[i] = parts;
            while (!todo.empty()) {
                const size_t k = todo.back(); todo.pop_back();
                for (size_t m = 0; m < spots.size(); ++m) if (made[m] >= 0 && part[m] < 0) {
                    const auto &x = f->points[k].next, &y = f->points[m].next;
                    if (std::find(x.begin(), x.end(), int(m)) != x.end() || std::find(y.begin(), y.end(), int(k)) != y.end()) { part[m] = parts; todo.push_back(m); }
                }
            }
            ++parts;
        }
        // The road goes on into every part that begins right at its end, otherwise into the nearest one.
        for (const uint64_t id : p.nodes) {
            const auto n = known.find(id);
            if (n == known.end()) continue;
            std::vector<std::pair<double, size_t>> near(size_t(parts), {60, 0});
            for (size_t i = 0; i < spots.size(); ++i) if (made[i] >= 0) if (const double d = pitwall::length(spots[i] - Vec2{n->second->x, n->second->z}); d < near[size_t(part[i])].first) near[size_t(part[i])] = {d, i};
            const double least = std::min_element(near.begin(), near.end())->first, reach = widths.contains(id) ? widths[id] * 0.75 + 3 : 10;
            for (const auto& [d, i] : near) if (d < 60 && (d <= least || d < reach)) line(uint32_t(use(id)), uint32_t(made[i]), usual);
        }
    }
    // A city is several areas; the largest one with a visible name is taken. Some lie on parts of the map that are not released: no road is near.
    std::map<uint64_t, std::pair<float, const MapSector::Node*>> best;
    for (const auto& s : sectors) for (const auto& c : s.cities) {
        const auto k = known.find(c.node);
        const float size = c.width * c.height + (c.hidden ? 0 : 1e12f);
        if (k == known.end() || !towns.contains(c.city)) continue;
        if (auto& b = best[c.city]; !b.second || size > b.first) b = {size, k->second};
    }
    const std::vector<double> total = networks(out);
    for (const auto& [id, b] : best) {
        GameRoads::City c = towns.at(id); c.x = b.second->x; c.z = b.second->z;
// The middle of the area may lie among houses. The city is put on the closest road, so that a way to it can be found.
        double near = 1500; const GameRoads::Node* road = nullptr;
        for (size_t i = 0; i < out.nodes.size(); ++i) if (const auto& n = out.nodes[i]; std::abs(n.x - c.x) < near && total[i] > 5000) if (const double d = std::hypot(double(n.x) - c.x, double(n.z) - c.z); d < near) { near = d; road = &n; }
        if (road) { c.x = road->x; c.z = road->z; out.cities.push_back(std::move(c)); }
    }
    std::sort(out.cities.begin(), out.cities.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    addFerries(out, sectors, crossings, known);
    return out;
}

std::vector<fs::path> mapMods(const std::vector<fs::path>& mods) {
    std::vector<fs::path> out;
    for (const fs::path& p : mods) if (const auto a = Archive::open(p)) for (const char* folder : {"map/europe", "def/world", "def/city", "def/ferry/connection"}) if (!a->list(folder).empty()) { out.push_back(p); break; }
    return out;
}

std::string gameRoadsStamp(const fs::path& game, const std::vector<fs::path>& mods) {
    std::string s = "2";                                                             // grows when the reading changes
    std::error_code ec;
    for (const fs::path& p : packages(game)) s += "|" + pathUtf8(p.filename()) + ":" + std::to_string(fs::file_size(p, ec));
    for (const fs::path& p : mods) s += "|" + pathUtf8(p) + ":" + std::to_string(int64_t(fs::last_write_time(p, ec).time_since_epoch().count()));
    return std::to_string(cityHash64(s));
}

std::optional<std::vector<std::string>> modsInLog(const std::string& log) {
    // "New profile selected", then "[mods] Active 3 mods", then a line for every package. Without mods the last two are missing.
    const size_t profile = log.rfind("New profile selected"), active = log.rfind("[mods] Active ");
    if (profile == std::string::npos && active == std::string::npos) return std::nullopt;
    std::vector<std::string> out;
    const std::string before = "[fs] device ", after = " mounted to mod pool.";
    for (size_t p = profile == std::string::npos ? log.rfind("[mods] Active ", active) : profile; (p = log.find(before, p)) != std::string::npos;) {
        const size_t from = p + before.size(), end = std::min(log.find('\n', from), log.size()), to = log.find(after, from);
        if (to < end) out.push_back(log.substr(from, to - from));
        p = end;
    }
    return out;
}

// The cache on the disk: made and read by the same computer, so plain records.
namespace { constexpr char kPacked[8] = {'P', 'W', 'R', 'O', 'A', 'D', 'S', '3'}; }
std::string packRoads(const GameRoads& r) {
    static_assert(sizeof(GameRoads::Node) == 12 && sizeof(GameRoads::Road) == 32);
    std::string s(kPacked, sizeof kPacked);
    const uint32_t n[2] = {uint32_t(r.nodes.size()), uint32_t(r.roads.size())};
    s.append(reinterpret_cast<const char*>(n), sizeof n);
    s.append(reinterpret_cast<const char*>(r.nodes.data()), r.nodes.size() * sizeof(GameRoads::Node));
    s.append(reinterpret_cast<const char*>(r.roads.data()), r.roads.size() * sizeof(GameRoads::Road));
    for (const GameRoads::City& c : r.cities) for (const std::string& v : {c.name, c.country, std::to_string(std::lround(c.x)), std::to_string(std::lround(c.z))}) s += v + '\n';
    return s;
}
std::optional<GameRoads> unpackRoads(const std::string& d) {
    if (d.size() < 16 || d.compare(0, 8, kPacked, 8) != 0) return std::nullopt;
    uint32_t n[2]; std::memcpy(n, d.data() + 8, sizeof n);
    const uint64_t end = 16 + uint64_t(n[0]) * 12 + uint64_t(n[1]) * 32;
    if (d.size() < end) return std::nullopt;
    GameRoads r;
    r.nodes.resize(n[0]); r.roads.resize(n[1]);
    if (n[0]) std::memcpy(r.nodes.data(), d.data() + 16, size_t(n[0]) * 12);
    if (n[1]) std::memcpy(r.roads.data(), d.data() + 16 + size_t(n[0]) * 12, size_t(n[1]) * 32);
    for (const GameRoads::Road& q : r.roads) if (q.a >= n[0] || q.b >= n[0]) return std::nullopt;
    std::vector<std::string> words;
    for (size_t a = size_t(end), b; a < d.size(); a = b + 1) { if ((b = d.find('\n', a)) == std::string::npos) return std::nullopt; words.push_back(d.substr(a, b - a)); }
    if (words.size() % 4) return std::nullopt;
    for (size_t i = 0; i < words.size(); i += 4) r.cities.push_back({words[i], words[i + 1], std::strtof(words[i + 2].c_str(), nullptr), std::strtof(words[i + 3].c_str(), nullptr)});
    return r;
}
}
