#include "garage.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "sii.h"

namespace pitwall {

const std::vector<Field>& setupFields() {
    static const std::vector<Field> fields{
        {"engine", "torque", Field::Number, 50, 20000},
        {"engine", "torque_curve", Field::Curve, 0, 1.5},
        {"engine", "rpm_idle", Field::Number, 200, 3000},
        {"engine", "rpm_limit", Field::Number, 1000, 20000},
        {"engine", "rpm_limit_neutral", Field::Number, 1000, 20000},
        {"engine", "rpm_range_power", Field::Range, 500, 20000},
        {"engine", "rpm_range_low_gear", Field::Range, 500, 20000},
        {"engine", "rpm_range_high_gear", Field::Range, 500, 20000},
        {"engine", "engine_brake", Field::Number, 0, 10},
        {"engine", "flywheel_inertia", Field::Number, 0.01, 50},
        {"transmission", "differential_ratio", Field::Number, 0.3, 20},
        {"transmission", "ratios_forward", Field::List, 0.1, 40},
        {"transmission", "ratios_reverse", Field::List, -40, -0.1},
        {"transmission", "stall_torque_ratio", Field::Number, 1, 5},
        {"transmission", "shift_time", Field::Number, 0.01, 5},
        {"chassis", "kerb_weight", Field::List, 100, 30000},
        {"chassis", "powered_axle", Field::Flag, 0, 1},
        {"chassis", "tank_size", Field::Number, 5, 3000},
        // Of this car only, unlike the physics below. Most mods leave them out, then the game takes the values of a truck.
        {"chassis", "cog_height", Field::Number, 0.05, 3},
        {"chassis", "sway_bar_stiffness", Field::Number, 0, 50},
        {"chassis", "suspension_damping_factor", Field::List, 0.01, 5},
        {"chassis", "caster_angle", Field::Number, 0, 15},
        {"chassis", "max_steering_angle", Field::Whole, 10, 70},
        {"chassis", "brake_rotor_diameter", Field::List, 0.1, 1},
        {"chassis", "air_resistance", Field::Number, 0.01, 10},
        {"f_tire", "grip_factor", Field::Number, 0.1, 5},
        {"r_tire", "grip_factor", Field::Number, 0.1, 5},
        {"f_tire", "wet_grip", Field::Number, 0.1, 10},
        {"r_tire", "wet_grip", Field::Number, 0.1, 10},
        {"f_tire", "roll_resistance", Field::Number, 0.1, 50},
        {"r_tire", "roll_resistance", Field::Number, 0.1, 50},
        {"physics", "brake_torque_factor", Field::Number, 0.1, 10},
        {"physics", "brake_balance", Field::Number, 0.3, 3},
        {"physics", "damping_scaling_front_factor", Field::Number, 0.1, 10},
        {"physics", "damping_scaling_rear_factor", Field::Number, 0.1, 10},
        {"physics", "sway_bar_stiffness_factor", Field::Number, 0, 20},
        {"physics", "air_resistance", Field::Number, 0, 20},
        {"physics", "slip_longitudinal_factor", Field::Number, 0.001, 5},
        {"physics", "slip_lateral_factor", Field::Number, 0.001, 5},
        {"physics", "rain_braking_difficulty", Field::Number, 0, 1},
        {"physics", "bristle_stiffness_longitudinal_factor", Field::Number, 0.05, 10},
        {"physics", "bristle_stiffness_lateral_factor", Field::Number, 0.05, 10},
        {"physics", "inertia_scaling_const", Field::Number, 0.05, 5},
        {"physics", "cabin_mass", Field::Number, 50, 3000},
    };
    return fields;
}

const std::vector<Part>& Car::parts(const std::string& part) const {
    if (part == "engine") return engines;
    if (part == "transmission") return transmissions;
    if (part == "chassis") return chassis;
    if (part == "f_tire") return frontTires;
    if (part == "r_tire") return rearTires;
    throw std::runtime_error("Unknown part " + part);
}
static bool isTire(const std::string& where) { return where.starts_with("f_tire/") || where.starts_with("r_tire/"); }

static const Field* field(const std::string& part, const std::string& key) {
    for (const Field& f : setupFields()) if (part == f.part && key == f.key) return &f;
    return nullptr;
}

// Numbers of a definition: "0.85", "(300, 0.468)", also "&3f800000" (raw bits of a float).
static std::vector<double> numbers(const std::string& s) {
    std::vector<double> out;
    for (size_t p = 0; p < s.size();) {
        if (s[p] == '&' && s.size() - p >= 9) {
            const uint32_t bits = uint32_t(std::strtoul(s.substr(p + 1, 8).c_str(), nullptr, 16));
            float f; static_assert(sizeof f == sizeof bits); std::memcpy(&f, &bits, sizeof f);
            if (std::isfinite(f)) out.push_back(f);
            p += 9;
            continue;
        }
        const char* begin = s.c_str() + p;
        char* end = nullptr;
        if ((*begin >= '0' && *begin <= '9') || *begin == '-' || *begin == '.' || *begin == '+') {
            const double v = std::strtod(begin, &end);
            if (end != begin) { if (std::isfinite(v)) out.push_back(v); p += size_t(end - begin); continue; }
        }
        ++p;
    }
    return out;
}
static std::string number(double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s += '0';                          // a float stays a float
    return s;
}

static Json readValues(const std::string& part, const std::string& text) {
    Json out = Json::object();
    const auto a = sii::parse(text);
    for (const Field& f : setupFields()) {
        if (part != f.part) continue;
        if (f.kind == Field::Number || f.kind == Field::Whole) { if (const auto v = sii::value(a, f.key)) if (const auto n = numbers(*v); n.size() == 1) out[f.key] = n[0]; continue; }
        if (f.kind == Field::Range) { if (const auto v = sii::value(a, f.key)) if (const auto n = numbers(*v); n.size() == 2) out[f.key] = n; continue; }
        Json list = Json::array();
        for (const std::string& v : sii::values(a, f.key)) {
            if (f.kind == Field::Flag) { list.push_back(v == "true" || v == "1"); continue; }
            const auto n = numbers(v);
            if (f.kind == Field::Curve && n.size() == 2) list.push_back(n);
            if (f.kind == Field::List && n.size() == 1) list.push_back(n[0]);
        }
        if (!list.empty()) out[f.key] = std::move(list);
    }
    return out;
}

static void applyValues(const std::string& part, const Json& values, std::string& text) {
    for (const auto& [key, v] : values.items()) {
        const Field* f = field(part, key);
        if (!f) continue;
        std::vector<std::string> out;
        switch (f->kind) {
        case Field::Number: out = {number(v)}; break;
        case Field::Whole: out = {std::to_string(std::lround(v.get<double>()))}; break;      // with "35.0" the game throws the whole file away and crashes
        case Field::Range: { const auto n = [&](int i) { return std::to_string(std::lround(v[i].get<double>())); }; out = {"(" + n(0) + ", " + n(1) + ")"}; break; }
        case Field::Flag: for (const Json& x : v) out.push_back(x.get<bool>() ? "true" : "false"); break;
        case Field::List: for (const Json& x : v) out.push_back(number(x)); break;
        case Field::Curve: for (const Json& x : v) out.push_back("(" + std::to_string(std::lround(x[0].get<double>())) + ", " + number(x[1]) + ")"); break;
        }
        sii::set(text, key, out, f->kind != Field::Number && f->kind != Field::Whole && f->kind != Field::Range);
    }
}

void Garage::validate(const Json& setup) {
    const auto wrong = [](const std::string& key) { throw std::runtime_error("Недопустимое значение: " + key); };
    if (!setup.is_object()) wrong("setup");
    for (const auto& [where, values] : setup.items()) {
        const std::string part = where.substr(0, where.find('/'));
        if (!values.is_object()) wrong(where);
        for (const auto& [key, v] : values.items()) {
            const Field* f = field(part, key);
            if (!f) wrong(key);
            const auto number = [&](const Json& n) { if (!n.is_number() || !std::isfinite(n.get<double>()) || n.get<double>() < f->min - 1e-9 || n.get<double>() > f->max + 1e-9) wrong(key); return n.get<double>(); };
            if (f->kind == Field::Number || f->kind == Field::Whole) { number(v); continue; }
            if (!v.is_array() || v.empty() || v.size() > 64) wrong(key);
            if (f->kind == Field::Range) { if (v.size() != 2 || number(v[0]) >= number(v[1])) wrong(key); }
            else if (f->kind == Field::Flag) { bool any = false; for (const Json& x : v) { if (!x.is_boolean()) wrong(key); any |= x.get<bool>(); } if (!any) throw std::runtime_error("Хотя бы одна ось должна быть ведущей"); }
            else if (f->kind == Field::List) {
                for (const Json& x : v) number(x);
                if (key == "ratios_forward") for (size_t i = 1; i < v.size(); ++i) if (v[i].get<double>() >= v[i - 1].get<double>()) throw std::runtime_error("Каждая следующая передача должна быть длиннее предыдущей");
            } else {
                double last = -1;
                for (const Json& x : v) {
                    if (!x.is_array() || x.size() != 2 || !x[0].is_number() || x[0].get<double>() <= last) wrong(key);
                    last = x[0]; number(x[1]);
                }
            }
        }
        if (values.contains("rpm_idle") && values.contains("rpm_limit") && values["rpm_idle"].get<double>() >= values["rpm_limit"].get<double>()) wrong("rpm_idle");
    }
}

std::string carId(std::string s) { return s.compare(0, 8, "vehicle.") == 0 ? s.substr(8) : s; }

// Mod names may carry colour tags: "[orange]Name[normal]".
static std::string plain(std::string s) {
    for (size_t a = s.find('['); a != std::string::npos; a = s.find('[', a)) {
        const size_t b = s.find(']', a);
        if (b == std::string::npos) break;
        s.erase(a, b - a + 1);
    }
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

void Garage::scan(const std::vector<fs::path>& folders, const fs::path& game) {
    cars_.clear(); texts_.clear(); unreadable_.clear(); physics_.reset();
    struct Package { std::string name; std::unique_ptr<Archive> files; fs::file_time_type time; std::vector<std::string> vehicles, complete; bool packed = false; };
    std::vector<Package> packages;
    std::error_code ec;
    for (const fs::path& folder : folders)
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e;
            const fs::path& p = it->path();
            std::string ext = pathUtf8(p.extension());
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            const bool dir = it->is_directory(e);
            if (dir ? !fs::is_directory(p / "def", e) : ext != ".scs" && ext != ".zip") continue;
            const std::string name = pathUtf8(p.filename());
            if (name == kPackage) continue;
            const auto take = [&](const std::string& name, std::unique_ptr<Archive> files, bool packed) {
                Package k{name, std::move(files), fs::last_write_time(p, e), {}, {}, packed};
                if (!k.files) { unreadable_.push_back(name); return; }
                for (const auto& v : k.files->list("def/vehicle/truck")) {
                    if (!v.folder) continue;
                    k.vehicles.push_back(v.name);
                    for (const auto& f : k.files->list("def/vehicle/truck/" + v.name)) if (!f.folder && f.name == "data.sii") k.complete.push_back(v.name);
                }
                packages.push_back(std::move(k));
            };
            auto files = Archive::open(p);
            auto inside = files ? files->packages() : decltype(files->packages()){};
            for (auto& [path, a] : inside) if (path != kPackage) take(name + " / " + path, std::move(a), true);
            if (inside.empty() || files->list("def").size()) take(name, std::move(files), false);
        }

    // The order of mods is chosen in the game and is unknown here. An add-on without a car of its own exists only to
    // replace files of the car, so it goes first; among equals the newer package does.
    std::stable_partition(packages.begin(), packages.end(), [](const Package& p) { return !p.packed; });     // an unpacked copy goes first
    std::vector<const Package*> order;
    for (const Package& p : packages) order.push_back(&p);
    std::stable_sort(order.begin(), order.end(), [](const Package* a, const Package* b) { return a->packed != b->packed ? b->packed : a->complete.empty() != b->complete.empty() ? a->complete.empty() : a->time > b->time; });
    const auto load = [&](const std::string& path, std::string* source) -> std::optional<std::string> {
        std::optional<std::string> encoded;
        for (const Package* p : order) {
            auto d = p->files->read(path);
            if (!d) continue;
            const bool sii = path.size() > 4 && path.compare(path.size() - 4, 4, ".sii") == 0;
            if (sii && !sii::isText(*d)) { if (!encoded) { encoded = std::move(d); if (source) *source = p->name; } continue; }
            if (source) *source = p->name;
            return d;
        }
        return encoded;
    };
    const auto part = [&](const std::string& kind, const std::string& path) {
        Part out;
        out.file = path;
        const auto raw = load(path, &out.source);
        if (!raw) return out;
        out.readable = sii::isText(*raw);
        if (!out.readable) return out;
        const std::string full = sii::expand(*raw, path.substr(0, path.rfind('/')), [&](const std::string& p) { return load(p, nullptr); });
        out.name = plain(sii::value(sii::parse(full), "name").value_or(""));
        out.values = readValues(kind, full);
        texts_[path] = full;
        return out;
    };

    for (const Package& owner : packages)
        for (const std::string& id : owner.complete) {
            if (cars_.count(id)) continue;
            Car c;
            c.id = id;
            c.package = owner.name; c.packed = owner.packed;
            const std::string root = "def/vehicle/truck/" + id + "/";
            const auto collect = [&](const char* kind) {
                std::vector<std::string> files;
                for (const Package* p : order)
                    for (const auto& f : p->files->list(root + kind))
                        if (!f.folder && f.name.size() > 4 && f.name.compare(f.name.size() - 4, 4, ".sii") == 0 && std::find(files.begin(), files.end(), f.name) == files.end()) files.push_back(f.name);
                std::sort(files.begin(), files.end());
                std::vector<Part> out;
                for (const std::string& f : files) if (Part q = part(kind, root + kind + "/" + f); !q.source.empty()) out.push_back(std::move(q));
                return out;
            };
            c.engines = collect("engine"); c.transmissions = collect("transmission"); c.chassis = collect("chassis");
            if (c.chassis.empty()) continue;                       // leftovers, not a car
            // Tyres lie in a folder shared by all cars: the ones that came with this car are its own.
            for (const char* kind : {"f_tire", "r_tire"}) for (const auto& f : owner.files->list(std::string("def/vehicle/") + kind))
                if (!f.folder && f.name.ends_with(".sii")) if (Part q = part(kind, std::string("def/vehicle/") + kind + "/" + f.name); !q.source.empty()) (kind[0] == 'f' ? c.frontTires : c.rearTires).push_back(std::move(q));
            // A package with one car is named after it; in a pack the car names itself.
            const auto manifest = owner.files->read("manifest.sii");
            const auto about = manifest ? sii::parse(*manifest) : std::vector<sii::Attribute>{};
            if (owner.complete.size() == 1) c.name = plain(sii::value(about, "display_name").value_or(""));
            if (c.name.empty()) if (const auto d = load(root + "data.sii", nullptr); d && sii::isText(*d))
                for (const std::string& s : sii::values(sii::parse(*d), "info")) if (s.find("@@") == std::string::npos) c.name += (c.name.empty() ? "" : " ") + plain(s);
            if (c.name.empty()) c.name = id;
            if (const auto icon = sii::value(about, "icon")) if (auto jpg = owner.files->read(*icon); jpg && jpg->size() < 400000 && jpg->compare(0, 2, "\xFF\xD8") == 0) c.icon = std::move(*jpg);
            cars_[id] = std::move(c);
        }

    // The game reads one of these, depending on its version: 1.62 has physics.sii. Its own def.scs tells which.
    std::string physics; std::optional<std::string> raw;
    if (const auto def = game.empty() ? nullptr : Archive::open(game / "def.scs")) for (const char* f : {"def/vehicle/physics.sii", "def/vehicle/physics2.sii"})
        if (physics.empty()) if ((raw = def->read(f)) && sii::isText(*raw)) physics = f;
    Part p;
    if (physics.empty()) { p = part("physics", physics = "def/vehicle/physics.sii"); if (!p.readable) p = part("physics", physics = "def/vehicle/physics2.sii"); }
    else {                                                               // not the file of some car mod: that one belongs to another car and may be off
        p.file = physics;
        p.readable = true; p.source = "def.scs"; p.values = readValues("physics", *raw); texts_[physics] = *raw;
    }
    if (p.readable) physics_ = std::move(p);
}

std::string Garage::text(const std::string& file) const { const auto it = texts_.find(file); return it == texts_.end() ? "" : it->second; }

static std::vector<std::pair<std::string, std::string>> frame(const std::string& about) {
    return {{"manifest.sii", "SiiNunit\n{\nmod_package : .package_name\n{\n\tpackage_version: \"1.0\"\n\tdisplay_name: \"PitWall Setup\"\n\tauthor: \"PitWall\"\n\tcategory[]: \"physics\"\n\tdescription_file: \"description.txt\"\n}\n}\n"}, {"description.txt", about}};
}

std::string Garage::build(const std::map<std::string, Json>& setups, const Json& physics) const {
    std::vector<std::pair<std::string, std::string>> files;
    std::string names;
    for (const auto& [id, setup] : setups) {
        const auto car = cars_.find(id);
        if (car == cars_.end()) continue;                          // the mod is gone, its setup waits
        const size_t before = files.size();
        for (const auto& [where, values] : setup.items()) {
            if (where == "physics" || values.empty()) continue;
            const std::string path = (isTire(where) ? "def/vehicle/" : "def/vehicle/truck/" + id + "/") + where;
            std::string t = text(path);
            if (t.empty()) throw std::runtime_error("Файл машины не читается: " + where);
            applyValues(where.substr(0, where.find('/')), values, t);
            files.push_back({path, t});
        }
        if (files.size() > before) names += (names.empty() ? "" : ", ") + car->second.name;
    }
    if (physics.is_object() && !physics.empty()) {
        if (!physics_) throw std::runtime_error("Файл физики не найден: он есть в def.scs игры");
        std::string t = text(physics_->file);
        applyValues("physics", physics, t);
        files.push_back({physics_->file, t});
    }
    if (files.empty()) return "";
    auto out = frame("Car setups made in PitWall. Keep this mod above the cars.\n" + names + "\n");
    out.insert(out.end(), std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
    return makeZip(out);
}

std::string Garage::emptyPackage() { return makeZip(frame("Car setups made in PitWall will be here. Keep this mod above the cars.\n")); }

RevZones revZones(const Json& engine, double limit, const std::vector<double>& ratios) {
    if (limit <= 0) limit = engine.value("rpm_limit", 0.0);
    if (limit <= 0) return {};
    double power = 0.92 * limit, working = 0.6 * limit;                     // a usual petrol engine, when there is no curve
    const Json curve = engine.value("torque_curve", Json::array());
    if (curve.size() > 1) {
        const auto torque = [&](double rpm) {
            size_t i = 1;
            while (i + 1 < curve.size() && curve[i][0].get<double>() < rpm) ++i;
            const double r0 = curve[i - 1][0], t0 = curve[i - 1][1], r1 = curve[i][0], t1 = curve[i][1];
            return r1 > r0 ? t0 + (t1 - t0) * std::clamp((rpm - r0) / (r1 - r0), 0.0, 1.0) : t1;
        };
        double most = 0, strongest = 0;
        for (double r = 0; r <= limit; r += limit / 400) {
            most = std::max(most, torque(r));
            if (r * torque(r) > strongest) { strongest = r * torque(r); power = r; }
        }
        for (double r = 0; r <= limit; r += limit / 400) if (r >= curve[0][0].get<double>() && torque(r) >= 0.9 * most) { working = r; break; }
    }
    const auto round = [](double v) { return std::round(v / 10) * 10; };
    const double yellow = std::clamp(power, 0.6 * limit, 0.92 * limit);     // past the power peak it is time to shift
    // Revs after shifting up at the yellow line; the step from the first gear is unusually long and does not count.
    double step = 0;
    int steps = 0;
    for (size_t i = ratios.size() > 2 ? 1 : 0; i + 1 < ratios.size(); ++i) if (ratios[i] > 0) { step += ratios[i + 1] / ratios[i]; ++steps; }
    working = std::max(working, yellow * (steps ? step / steps : 0.8));
    return {round(std::min(working, yellow - 0.05 * limit)), round(yellow), round(0.97 * limit)};
}

Json Garage::compare(const Fitted& f, const Json& setup) const {
    Json out{{"state", "unknown"}, {"engine", ""}, {"transmission", ""}};
    const auto it = cars_.find(f.id);
    if (it == cars_.end() || (f.ratios.empty() && f.rpmLimit <= 0)) return out;
    const auto near = [](double a, double b) { return std::abs(a - b) <= 0.002 * std::max(1.0, std::abs(b)); };
    const auto with = [&](const Part& p, const char* kind) {
        Json v = p.values;
        const std::string key = std::string(kind) + p.file.substr(p.file.rfind('/'));
        if (setup.contains(key)) v.update(setup[key]);
        return v;
    };
    const auto gearbox = [&](const Json& v) {
        const Json list = v.value("ratios_forward", Json::array());
        if (list.empty() || list.size() != f.ratios.size() || !near(f.differential, v.value("differential_ratio", 0.0))) return false;
        for (size_t i = 0; i < list.size(); ++i) if (!near(f.ratios[i], list[i])) return false;
        return true;
    };
    const auto engine = [&](const Json& v) { return v.contains("rpm_limit") && near(f.rpmLimit, v["rpm_limit"]); };
    int setupHits = 0, factoryHits = 0, changed = 0, misses = 0;
    const auto check = [&](const std::vector<Part>& parts, const char* kind, const auto& matches) {
        const Part *mine = nullptr, *factory = nullptr;
        bool readable = false;
        for (const Part& p : parts) {
            if (!p.readable) continue;
            readable = true;
            if (!mine && matches(with(p, kind))) mine = &p;
            if (!factory && matches(p.values)) factory = &p;
        }
        if (!readable) return;
        const Part* p = mine ? mine : factory;
        if (!p) { ++misses; return; }
        out[kind] = p->file.substr(p->file.rfind('/') + 1);
        // Only values the telemetry shows can tell the setup from the factory state.
        if (with(*p, kind) == p->values) return;
        const bool visible = !matches(p->values) || !matches(with(*p, kind));
        if (!visible) return;
        ++changed;
        ++(mine ? setupHits : factoryHits);
    };
    check(it->second.transmissions, "transmission", gearbox);
    check(it->second.engines, "engine", engine);
    out["state"] = misses ? "other" : factoryHits ? "factory" : setupHits ? "setup" : "unknown";
    return out;
}
}
