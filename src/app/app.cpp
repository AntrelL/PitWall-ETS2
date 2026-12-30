#include "app.h"
#include "input.h"
#include "setups.h"
#include "team.h"
#include "game.h"
#include "lang.h"
#include "saves.h"
#include <tuple>

namespace pitwall {

static std::string dump(const Json& j) { return j.dump(-1, ' ', false, Json::error_handler_t::replace); }
// Strings from the game may contain broken UTF-8 (mods); storage needs valid text.
static std::string clean(const std::string& s) { return Json::parse(dump(Json(s))).get<std::string>(); }

App::App(Host host, fs::path dataDir, std::string pluginDll, bool demo, std::string selftest, const std::string& invite)
    : host_(std::move(host)), dataDir_(std::move(dataDir)), pluginDll_(std::move(pluginDll)), selftest_(std::move(selftest)), updater_(dataDir_ / "update") {
    config_ = Json::parse(readFile(dataDir_ / "config.json").value_or("{}"), nullptr, false);
    if (!config_.is_object()) config_ = Json::object();
    if (!config_.contains("gamePath")) config_["gamePath"] = pathUtf8(game::locate());
    engine_.onEvent = [this](const EngineEvent& e) { if (!seeding_) send("race", {{"type", e.type}, {"text", e.text}}); };
    engine_.onRun = [this](Run&& r) { finishRun(std::move(r)); };
    if (const std::string l = config_.value("lang", ""); l != "ru" && l != "en") config_["lang"] = selftest_.empty() ? "en" : "ru";
    hud_.setEnglish(english());
    engine_.autoRearm = config_.value("autoRearm", true);
    hud_.setEnabled(config_.value("hud", false));
    link_.onRequest = [this](int window, const std::string& t) { onMessage(window, t); };
    link_.onAnswer = [this](int window, const std::string& method, const Json& p, const std::string& t) { linkAnswer(window, method, p, t); };
    link_.onEvent = [this](const std::string& t) { linkEvent(t); };
    link_.onLink = [this](bool up) { if (up) { askDriver("library", "library", Json::object()); send("reload", {{"from", 0}}); } else { missingRuns_.clear(); fetching_ = false; libraryIn_ = -1; } };
    startLink(invite);
    openLibrary(!link_.remote() && (demo || config_.value("demo", false)));
    try { startScreens(); } catch (const std::exception&) { config_["screens"]["on"] = false; }
    if (selftest_.empty()) { updatePlugin(); updater_.check(); }
}

// The plugin travels inside the exe. If the game has an older one, replace it silently; never install it uninvited.
void App::updatePlugin() {
    const fs::path dir = pathFromUtf8(config_.value("gamePath", ""));
    try { if (game::pluginState(dir, pluginDll_) == game::PluginState::Outdated && !game::isRunning()) game::installPlugin(dir, pluginDll_); }
    catch (const std::exception&) {}                        // the settings page shows the state and offers a retry
}

void App::setTarget(std::optional<Vec2> at, const std::string& name, bool fast) {
    target_ = at; guideFast_ = fast; targetName_ = at ? name : "";
    hud_.setTarget(at, targetName_);
    findGuide();
}

const RoadGraph& App::graph() {
    if (!graph_ || graphPoints_ != roads_->points().size()) { graph_ = std::make_unique<RoadGraph>(roads_->points()); graphPoints_ = roads_->points().size(); }
    return *graph_;
}

std::vector<RouteLeg> App::route(const std::vector<Vec2>& points, bool closed, bool fast) {
    std::vector<RouteLeg> out;
    const auto world = world_.graph();
    const size_t n = points.size(), legs = n < 2 ? 0 : closed && n > 2 ? n : n - 1;
    for (size_t i = 0; i < legs; ++i) {
        const Vec2 a = points[i], b = points[(i + 1) % n];
        // A leg begins where the one before has ended, the last one of a circuit ends where the first began.
        const bool after = i && out.back().onRoad, home = i + 1 == n && out.front().onRoad;
        RouteLeg l;
        if (world) l = world->leg(after ? out.back().path.back() : a, home ? out.front().path.front() : b, after, home, fast);
        if (!l.onRoad) l = graph().route({a, b}, false).at(0);
        out.push_back(std::move(l));
    }
    return out;
}

// The log of the game tells which mods it has loaded. After its start it says nothing until a profile is chosen: then the last known mods count.
void App::startWorld(bool driving) {
    if (demo_ || link_.remote()) { world_.stop(); return; }
    auto now = modsInLog(readFile(game::documents() / "game.log.txt").value_or(""));
    if (!now && driving) now.emplace();
    if (now) {
        Json mods = Json::array();
        for (const std::string& p : *now) if (const fs::path f = game::hostPath(p); !f.empty()) mods.push_back(pathUtf8(f));
        if (config_.value("mapMods", Json::array()) != mods) { config_["mapMods"] = mods; saveConfig(); }
    }
    std::vector<fs::path> mods;
    for (const Json& p : config_.value("mapMods", Json::array())) mods.push_back(pathFromUtf8(p));
    world_.start(pathFromUtf8(config_.value("gamePath", "")), mods, dataDir_ / "game-roads.bin");
}
Json App::worldState() const {
    static constexpr const char* names[] = {"none", "reading", "ready", "failed"};
    const auto g = world_.graph();
    Json cities = Json::array();
    if (g) for (const auto& c : g->roads().cities) cities.push_back({clean(c.name), clean(c.country), std::lround(c.x), std::lround(c.z), 1});
    Json ferries = Json::array(), mods = Json::array();
    if (g) for (const Vec2& p : g->ferries()) { ferries.push_back(std::lround(p.x)); ferries.push_back(std::lround(p.z)); }
    for (const std::string& m : world_.mods()) mods.push_back(clean(m));
    return {{"status", names[int(world_.status())]}, {"cities", cities}, {"ferries", ferries}, {"mods", mods}, {"roads", g ? g->roads().roads.size() : 0}, {"tile", GameGraph::kTile}};
}

static Json pairs(const std::vector<Vec2>& points) {
    Json a = Json::array();
    for (const Vec2& p : points) a.push_back({std::round(p.x * 10) / 10, std::round(p.z * 10) / 10});
    return a;
}

void App::findGuide() {
    const bool had = !guide_.empty();
    guide_.clear(); sinceGuide_ = 0; guideFerry_ = false;
    if (target_ && connection_ == Connection::Live) if (RouteLeg l = route({{car_.x, car_.z}, *target_}, false, guideFast_).at(0); l.onRoad) { guide_ = std::move(l.path); guideFerry_ = l.ferry; }
    hud_.setGuide(std::nullopt, 0);
    if (had || !guide_.empty()) send("guide", {{"path", pairs(guide_)}});
}

// The way is found again when the driver leaves it, and looked for now and then when there was none.
void App::guideStep(double seconds) {
    if (!target_ || connection_ != Connection::Live) return;
    sinceGuide_ += seconds;
    const Vec2 car{car_.x, car_.z};
    if (guide_.empty()) { if (sinceGuide_ > 10) findGuide(); }
    else if (sinceGuide_ > 3 && nearestOnPath(guide_, car).offset > 60) findGuide();
    if (guide_.empty()) return;
    const Following f = follow(guide_, car, std::max(30.0, std::abs(double(car_.speed)) * 1.5));
    const double rest = length(*target_ - guide_.back());        // the point may lie beside the road
    guideLeft_ = f.left + f.offset + rest;
    hud_.setGuide(f.left < 30 ? *target_ : f.aim, guideLeft_);
}

Json App::updateState() const {
    static constexpr const char* names[] = {"idle", "checking", "upToDate", "available", "downloading", "ready", "failed"};
    const Updater::State s = updater_.state();
    return {{"status", names[int(s.status)]}, {"version", s.version}, {"notes", clean(s.notes)}, {"error", clean(s.error)}};
}

static std::string base64(const std::string& d) {
    static constexpr char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < d.size(); i += 3) {
        const uint32_t v = uint32_t(uint8_t(d[i])) << 16 | (i + 1 < d.size() ? uint32_t(uint8_t(d[i + 1])) << 8 : 0) | (i + 2 < d.size() ? uint8_t(d[i + 2]) : 0);
        out += abc[v >> 18]; out += abc[v >> 12 & 63]; out += i + 1 < d.size() ? abc[v >> 6 & 63] : '='; out += i + 2 < d.size() ? abc[v & 63] : '=';
    }
    return out;
}

std::vector<fs::path> App::modFolders() const {
    if (demo_) return {store_->root() / "mod"};
    std::vector<fs::path> out{game::documents() / "mod"};
    for (const Json& f : config_.value("modFolders", Json::array())) out.push_back(pathFromUtf8(f));
    return out;
}

void App::scanGarage() {
    auto g = std::make_unique<Garage>();
    g->scan(modFolders(), demo_ ? fs::path() : pathFromUtf8(config_.value("gamePath", "")));
    garage_ = std::move(g);
    vehicleChanged();
}

// The driver's own zones come first, then the ones calculated for the engine that is really fitted.
Json App::zonesNow() const {
    if (const Json own = ownZones(setups_, fitted_.id); !own.empty()) return own;
    Json engine = Json::object();
    if (const auto it = garage_->cars().find(fitted_.id); it != garage_->cars().end()) {
        const std::string file = comparison_.value("engine", "");
        const Part* part = nullptr;
        for (const Part& p : it->second.engines) if (p.readable && (!part || p.file.ends_with("/" + file))) part = &p;
        if (part) {
            engine = part->values;
            if (comparison_.value("state", "") == "setup") engine.update(activeValues(setups_, fitted_.id).value("engine/" + part->file.substr(part->file.rfind('/') + 1), Json::object()));
        }
    }
    return zonesJson(pitwall::revZones(engine, fitted_.rpmLimit, fitted_.ratios));
}

Json App::garageState() const {
    Json cars = Json::array(), folders = Json::array(), fields = Json::array();
    const auto parts = [](const std::vector<Part>& list) {
        Json a = Json::array();
        for (const Part& p : list) a.push_back({{"file", p.file.substr(p.file.rfind('/') + 1)}, {"name", clean(p.name)}, {"source", p.source}, {"readable", p.readable}, {"values", p.values}});
        return a;
    };
    for (const auto& [id, c] : garage_->cars()) {
        Json engines = parts(c.engines);                                     // each with its calculated zones
        for (size_t i = 0; i < engines.size(); ++i) engines[i]["zones"] = autoZones(c, c.engines[i], setups_, id == fitted_.id ? fitted_.rpmLimit : 0);
        cars.push_back({{"id", id}, {"name", clean(c.name)}, {"package", c.package}, {"packed", c.packed}, {"icon", c.icon.empty() ? "" : "data:image/jpeg;base64," + base64(c.icon)},
                        {"engine", engines}, {"transmission", parts(c.transmissions)}, {"chassis", parts(c.chassis)}, {"f_tire", parts(c.frontTires)}, {"r_tire", parts(c.rearTires)}});
    }
    bool first = true;
    for (const fs::path& f : modFolders()) { std::error_code ec; folders.push_back({{"path", pathUtf8(f)}, {"own", first}, {"exists", fs::is_directory(f, ec)}}); first = false; }
    for (const Field& f : setupFields()) fields.push_back({{"part", f.part}, {"key", f.key}, {"kind", int(f.kind)}, {"min", f.min}, {"max", f.max}});
    // Compared by content: also true when the file was replaced or the car mod has been updated.
    std::string status = "none", error;
    try {
        const std::string mod = setupPackage(*garage_, setups_);
        const auto now = readFile(modFolders().front() / Garage::kPackage);
        status = mod.empty() && (!now || *now == Garage::emptyPackage()) ? "none" : now && *now == mod ? "installed" : "changed";
    } catch (const std::exception& e) { status = "changed"; error = e.what(); }
    Json out{{"cars", cars}, {"fields", fields}, {"folders", folders}, {"unreadable", garage_->unreadable()}, {"setups", setups_.value("cars", Json::object())},
             {"physicsCar", setups_.value("physicsCar", "")}, {"presets", setups_.value("presets", Json::array())}, {"status", status}, {"error", error}, {"physics", nullptr}};
    if (const auto& p = garage_->physics()) out["physics"] = {{"source", p->source}, {"values", p->values}};
    return out;
}

// The driver has changed the car, or the game has loaded it with other parts.
void App::vehicleChanged() {
    revZones_ = Json::array();
    if (fitted_.id.empty()) { vehicleName_.clear(); comparison_ = Json::object(); return; }
    if (!garage_) { scanGarage(); return; }                             // comes back here
    const auto it = garage_->cars().find(fitted_.id);
    std::string name = it != garage_->cars().end() ? clean(it->second.name) : clean(std::string(snapshot_.vehicleBrand) + (snapshot_.vehicleBrand[0] ? " " : "") + snapshot_.vehicleName);
    if (name != vehicleName_) {
        vehicleName_ = std::move(name);
        engine_.setVehicle(vehicleName_);
        send("race", {{"type", "info"}, {"text", "Пилот в машине: " + vehicleName_}});
    }
    comparison_ = garage_->compare(fitted_, activeValues(setups_, fitted_.id));
    revZones_ = zonesNow();
}

void App::demoLoadsMods() {
    if (!garage_) garage_ = std::make_unique<Garage>(), garage_->scan(modFolders(), {});
    const auto it = garage_->cars().find(fitted_.id);
    if (it == garage_->cars().end()) return;
    Json engine = it->second.engines.at(0).values, box = it->second.transmissions.at(0).values;
    std::error_code ec;
    if (fs::exists(modFolders().front() / Garage::kPackage, ec)) {
        const Json v = activeValues(setups_, fitted_.id);
        engine.update(v.value("engine/" + fs::path(it->second.engines[0].file).filename().string(), Json::object()));
        box.update(v.value("transmission/" + fs::path(it->second.transmissions[0].file).filename().string(), Json::object()));
    }
    fitted_.rpmLimit = engine["rpm_limit"]; fitted_.differential = box["differential_ratio"]; fitted_.ratios = box["ratios_forward"].get<std::vector<double>>();
}

void App::saveConfig() { writeFileAtomic(dataDir_ / "config.json", dump(config_)); }

void App::send(const char* event, const Json& data) {
    const std::string name = event, t = "{\"event\":\"" + name + "\",\"data\":" + dump(data) + "}";
    host_.post(0, t);
    toScreens(name, data);
    if (name == "screens") { const Json d = driverPanels(); link_.broadcast("driverPanels", d, dump({{"event", "driverPanels"}, {"data", d}})); return; }
    if (name != "update" && name != "lang" && name != "notice" && name != "link" && name != "ptt") link_.broadcast(name, data, t);
}

void App::post(int window, const std::string& text, bool bulk) { if (window >= Link::kStep) link_.answer(window, text, bulk); else host_.post(window, text); }

// ---- the driver on another computer -------------------------------------------
static bool starts(const std::string& s, std::initializer_list<const char*> list) { return std::any_of(list.begin(), list.end(), [&](const char* p) { return s.starts_with(p); }); }

// What the driver's computer does for the engineer. Files, settings and the installation stay in the driver's hands; of the saves only a pit stop changes wear and fuel.
static bool allowedRemotely(const std::string& m) {
    return m == "state" || m == "library" || m == "game.state" || m == "game.command" || m == "roads.clear" || m == "roads.route" || m == "map.tiles" || m == "map.overview" ||
           m == "garage.state" || m == "garage.scan" || m == "garage.save" || m == "garage.install" || starts(m, {"tracks.", "runs.", "record.", "race.", "pit.", "markers.", "radio.", "garage.preset.", "team.", "room.", "driver."});
}
// Requests about this computer itself are never sent to the driver.
static bool ownBusiness(const std::string& m) { return starts(m, {"window.", "dev.", "ui.", "lang.", "update.", "file.", "link.", "demo.", "screens.", "panels."}); }
// Without the driver the engineer still has the copied library.
static bool worksOffline(const std::string& m) { return m == "state" || m == "game.state" || m == "race.reference" || starts(m, {"tracks.", "runs."}); }

void App::startLink(const std::string& invite) {
    readTalkButton();
    Json& l = config_["link"];
    if (!l.is_object()) l = Json::object();
    if (l.value("key", "").empty()) l["key"] = newLinkKey();
    if (!invite.empty()) l["invite"] = invite;
    try {
        if (const std::string i = l.value("invite", ""); !i.empty()) link_.connect(i);
        else link_.listen(l.value("listen", "off"), uint16_t(l.value("port", int(kLinkPort))), l["key"]);
    } catch (const std::exception& e) { l["listen"] = "off"; l["invite"] = ""; }
    saveConfig();
}

// ---- phones ------------------------------------------------------------------
static bool knownLayout(const std::string& l) { return l == "race" || l == "revs" || l == "times" || l == "car" || l == "dials" || l == "classic"; }
static Json checkedPanels(const Json& all) {
    if (!all.is_array() || all.size() > 60) throw std::runtime_error("Неверная панель");
    Json out = Json::array();
    for (const Json& p : all) {
        const std::string id = p.at("id"), name = p.at("name");
        const Json& items = p.at("items");
        if (id.empty() || id.size() > 32 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") != std::string::npos || knownLayout(id) || name.empty() || name.size() > 240 || !items.is_array() || items.size() > 80) throw std::runtime_error("Неверная панель");
        Json q{{"id", id}, {"name", name}, {"look", p.value("look", "") == "classic" ? "classic" : "modern"}, {"w", std::clamp(p.at("w").get<int>(), 160, 7680)}, {"h", std::clamp(p.at("h").get<int>(), 160, 7680)}, {"items", Json::array()}};
        for (const Json& i : items) {
            const int w = std::clamp(i.at("w").get<int>(), 1, 24), h = std::clamp(i.at("h").get<int>(), 1, 24);
            q["items"].push_back({{"t", i.at("t").get<std::string>().substr(0, 20)}, {"s", i.at("s").get<std::string>().substr(0, 20)}, {"x", std::clamp(i.at("x").get<int>(), 0, 24 - w)}, {"y", std::clamp(i.at("y").get<int>(), 0, 24 - h)}, {"w", w}, {"h", h}});
        }
        out.push_back(std::move(q));
    }
    return out;
}

void App::startScreens() {
    Json& c = config_["screens"];
    if (!c.is_object()) c = Json::object();
    if (!c.contains("devices") || !c["devices"].is_object()) c["devices"] = Json::object();
    if (c.value("key", "").empty()) c["key"] = newLinkKey();
    screens_.reset();
    if (!c.value("on", false)) return;
    // Automated checks run side by side: any free port, and nothing outside of this computer.
    screens_ = std::make_unique<Screens>(selftest_.empty() ? uint16_t(c.value("port", int(kScreensPort))) : uint16_t(0), c["key"], !selftest_.empty() || c.value("local", false), host_.phonePage);
    screens_->onOpen = [this](const Screens::Hello& h) {
        Json& all = config_["screens"]["devices"];
        if (!all.contains(h.id) && all.size() >= 20) for (auto it = all.begin(); it != all.end(); ++it) if (!screens_->online(it.key())) { all.erase(it); break; }
        Json& d = all[h.id];
        const Json was = d;
        if (!d.is_object()) d = {{"layout", "race"}};
        d["name"] = clean(h.name.empty() ? "Screen" : h.name); d["w"] = h.w; d["h"] = h.h;
        if (d != was) saveConfig();
        showLayout(h.id);
        send("screens", screens());
    };
    screens_->onClose = [this] { send("screens", screens()); };
}

Json App::screens() const {
    const Json c = config_.value("screens", Json::object());
    Json out{{"on", !!screens_}, {"addresses", Json::array()}, {"devices", Json::array()}};
    if (!screens_) return out;
    std::vector<std::string> ips = localAddresses();
    if (!selftest_.empty()) ips = {"127.0.0.1"};
    for (const std::string& ip : ips) out["addresses"].push_back("http://" + ip + ":" + std::to_string(screens_->port()) + "/?k=" + c.at("key").get<std::string>());
    for (const auto& [id, d] : c.at("devices").items()) { Json j = d; j["id"] = id; j["online"] = screens_->online(id); out["devices"].push_back(std::move(j)); }
    return out;
}

Json App::panels() const {
    const Json j = Json::parse(readFile(dataDir_ / "panels.json").value_or("[]"), nullptr, false);
    try { return checkedPanels(j); } catch (const std::exception&) { return Json::array(); }
}

// The pits set up the dashboard in the car through the program of the driver. The address of the phones stays with the driver.
Json App::driverPanels() const {
    Json s = screens();
    s.erase("addresses");
    return {{"panels", panels()}, {"screens", s}};
}

void App::showLayout(const std::string& device) {
    if (!screens_) return;
    const Json own = panels();
    for (const auto& [id, d] : config_["screens"]["devices"].items()) {
        if (!device.empty() && device != id) continue;
        const std::string layout = d.value("layout", "race");
        Json m{{"layout", knownLayout(layout) ? layout : "race"}, {"lang", english() ? "en" : "ru"}, {"h12", config_.value("ui", Json::object()).value("h12", false)}};
        for (const Json& p : own) if (p["id"] == layout) m["panel"] = p;
        screens_->send(id, dump(m));
    }
}

// Only what panels draw: a phone gets a shorter message with the same names as the live event.
void App::toScreens(const std::string& event, const Json& d) {
    if (!screens_ || !screens_->active()) return;
    if (event == "race" && d.value("type", "") == "pit" && d.contains("say")) { screens_->send("", dump({{"say", d["say"]}})); return; }
    if (event != "live") return;
    Json l{{"connection", d.at("connection")}};
    if (d.contains("car")) {
        l["car"] = d["car"];
        l["state"] = d["state"];
        for (const char* k : {"wheels", "setup"}) l["state"].erase(k);
        const Json& race = d["race"];
        l["race"] = {{"delta", race.value("delta", Json())}};
        if (race.contains("run")) {
            Json& r = l["race"]["run"] = race["run"];
            r.erase("laps");
            if (r["passes"].size() > 1) r["passes"] = Json::array({r["passes"].back()});
        }
    }
    screens_->live(dump({{"live", l}}));
}

Json App::radio() const {
    const Json ui = config_.value("ui", Json::object());
    const Json r = ui.is_object() ? ui.value("radio", Json::object()) : Json::object();
    return r.is_object() ? r : Json::object();
}
void App::readTalkButton() { const Json r = radio(); talkButton_ = r.value("on", false) ? r.value("key", "") : ""; }

void App::soundStep(double seconds) {
    if ((sinceSound_ += seconds) > 1) {
        sinceSound_ = 0;
        const Json r = radio();
        sound_.open(r.value("on", false) && r.value("cabin", 0.5) > 0 && !demo_ && !link_.remote());
    }
    if (soundWorks_ != sound_.working()) { soundWorks_ = !soundWorks_; host_.post(0, dump({{"event", "cabin"}, {"data", {{"works", soundWorks_}}}})); }
    const std::vector<int16_t> s = sound_.take();
    if (!s.empty()) host_.post(soundWindow_, dump({{"event", "cabin"}, {"data", {{"sound", base64(std::string(reinterpret_cast<const char*>(s.data()), s.size() * 2))}}}}));
}

void App::askDriver(const std::string& id, const std::string& method, const Json& params) {
    link_.request(0, id, method, params, dump({{"id", id}, {"method", method}, {"params", params}}));
}

void App::linkAnswer(int window, const std::string& method, const Json& p, const std::string& t) {
    if (window) {
        if (method == "state") {                           // the driver's state in the engineer's program
            Json m = Json::parse(t, nullptr, false);
            if (m.is_object() && m.contains("result")) {
                m["result"].update(ownState());
                host_.post(window, dump(m));
                return;
            }
        }
        if (method == "runs.delete" && t.find("\"error\"") == std::string::npos) for (const Json& id : p.value("ids", Json::array())) store_->deleteRun(id);
        host_.post(window, t);
        return;
    }
    if (method == "runs.get") fetching_ = false;
    if (t.find("\"result\":") == std::string::npos) return;
    try {
        if (method == "library") takeLibrary(Json::parse(t)["result"]);
        else if (method == "runs.get") {
            const size_t from = t.find("\"result\":") + 9;
            if (const auto it = missingRuns_.find(p.at("id")); it != missingRuns_.end()) { const Json summary = std::move(it->second); missingRuns_.erase(it); store_->putRun(summary["id"], t.substr(from, t.size() - from - 1), summary); }
        }
    } catch (const std::exception&) {}                     // a broken answer costs only this copy
    fetchRuns();
}

void App::linkEvent(const std::string& t) {
    host_.post(0, t);
    if (screens_ && screens_->active() && (t.starts_with("{\"event\":\"live\"") || t.starts_with("{\"event\":\"race\""))) try { const Json m = Json::parse(t); toScreens(m.at("event"), m.at("data")); } catch (const std::exception&) {}
    if (t.starts_with("{\"event\":\"runs\"") || t.starts_with("{\"data\":{") || t.starts_with("{\"event\":\"reload\"")) libraryIn_ = 1;   // runs, sync, reload
}

// Tracks are edited on both sides, even apart; the version both had last time shows who has changed what.
void App::takeLibrary(const Json& d) {
    if (d.at("demo").get<bool>()) return;                  // a demo is not worth keeping
    Json before = config_["link"].value("tracks", Json::object()), after = Json::object();
    std::map<std::string, Track> theirs;
    for (const Json& j : d.at("tracks")) { Track t = j.get<Track>(); theirs[t.id] = t; }
    const auto was = [&](const std::string& id) { return before.value(id, ""); };
    const std::map<std::string, Track> mine = store_->tracks();
    for (const auto& [id, t] : mine) {
        const auto it = theirs.find(id);
        if (it == theirs.end()) {
            if (was(id) == t.updatedAt) store_->deleteTrack(id);          // deleted by the driver
            else { askDriver("put " + id, "tracks.put", {{"track", t}}); after[id] = t.updatedAt; }
        } else if (it->second.updatedAt != t.updatedAt && was(id) != t.updatedAt) {
            if (was(id) == it->second.updatedAt) { askDriver("put " + id, "tracks.put", {{"track", t}}); after[id] = t.updatedAt; theirs.erase(it); }
            else { Track copy = t; copy.id.clear(); copy.name += " (2)"; copy = store_->saveTrack(copy); askDriver("put " + copy.id, "tracks.put", {{"track", copy}}); after[copy.id] = copy.updatedAt; }   // changed on both sides: keep both
        }
    }
    for (const auto& [id, t] : theirs) { if (const auto it = mine.find(id); it == mine.end() || it->second.updatedAt != t.updatedAt) store_->putTrack(t); after[id] = t.updatedAt; }
    config_["link"]["tracks"] = after;
    if (store_->root() == dataDir_) writeFileAtomic(store_->root() / "markers.json", dump(d.at("markers")));
    selectTrack(d.value("selectedTrack", ""));             // saves the settings too
    missingRuns_.clear();
    for (const Json& r : d.at("runs")) {
        const std::string id = r.at("id");
        const auto it = store_->runs().find(id);
        if (it != store_->runs().end()) { if (it->second != r) store_->putRun(id, "", r); }
        else if (!store_->inTrash(id)) missingRuns_[id] = r;
    }
}

// One at a time, the newest first.
void App::fetchRuns() {
    if (fetching_ || missingRuns_.empty() || !link_.ready()) return;
    fetching_ = true;
    askDriver("run", "runs.get", {{"id", missingRuns_.rbegin()->first}});
}

// Demo data lives in its own folder and never mixes with real runs.
void App::openLibrary(bool demo) {
    engine_.setTrack(std::nullopt);
    if (roads_) roads_->flush();
    demo_ = demo;
    connection_ = Connection::Offline;
    snapshot_ = {}; car_ = {};
    recording_ = false; recorded_.clear(); newRoads_ = Json::array(); pinnedReference_.clear();
    setTarget(std::nullopt, ""); graph_.reset();
    const fs::path root = demo ? dataDir_ / "demo" : dataDir_;
    store_ = std::make_unique<Store>(root);
    roads_ = std::make_unique<RoadMap>(root / "roads.bin");
    driver_ = demo ? std::make_unique<DemoDriver>(std::random_device{}()) : nullptr;
    garage_.reset(); fitted_ = {}; vehicleName_.clear(); comparison_ = Json::object();
    setups_ = Json::parse(readFile(root / "garage.json").value_or("{}"), nullptr, false);
    if (!setups_.is_object()) setups_ = Json::object();
    if (demo) writeFileAtomic(root / "mod" / "demo_gt.scs", DemoDriver::demoMod());
    if (std::error_code ec; demo && !fs::exists(root / "markers.json", ec)) {
        const Vec2 b = DemoDriver::pitBox();
        writeFileAtomic(root / "markers.json", dump(Json::array({{{"id", "demopit"}, {"name", english() ? "Pits" : "Питы"}, {"kind", "pit"}, {"x", b.x}, {"z", b.z}}})));
    }
    try { team_ = checkedTeam(Json::parse(readFile(root / "team.json").value_or("{}"))); } catch (const std::exception&) { team_ = checkedTeam(Json::object()); }
    lastRun_.reset(); race_ = Json(); event_.reset(); told_ = Json(); joined_.clear(); std::filesystem::create_directories(root / "races");
    pitRead();
    if (demo && store_->tracks().empty() && store_->runs().empty()) seedDemo();
    selectTrack(config_.value(demo ? "demoTrack" : "track", ""));
    startWorld();
    try { startRoom(); } catch (const std::exception&) {}
}

void App::seedDemo() {
    seeding_ = true;
    const Track t = store_->saveTrack(DemoDriver::demoTrack());
    DemoDriver d(7);
    engine_.setTrack(t); engine_.setVehicle("PitWall Demo GT"); engine_.arm();
    for (int i = 0; i < 60 * 60 * 30 && store_->runs().size() < 6; ++i) {
        const Phase p = engine_.phase();
        const size_t before = store_->runs().size();
        const MotionSample m = d.step(1 / 60.0, p != Phase::Running, p == Phase::Running);
        engine_.feed(m);
        roads_->add(m.x, m.z);
        if (store_->runs().size() != before) d.retune();
    }
    store_->saveTrack(DemoDriver::rallyTrack());
    seeding_ = false;
}

void App::selectTrack(const std::string& id) {
    const auto it = store_->tracks().find(id);
    pinnedReference_.clear(); lastRun_.reset();
    if (it == store_->tracks().end()) engine_.setTrack(std::nullopt);
    else { engine_.setTrack(it->second); refreshReference(); }
    config_[demo_ ? "demoTrack" : "track"] = it == store_->tracks().end() ? "" : id;
    saveConfig();
}

void App::refreshReference() {
    if (!engine_.track()) return;
    const Track& t = *engine_.track();
    if (!pinnedReference_.empty() && !store_->runs().count(pinnedReference_)) pinnedReference_.clear();
    const auto id = pinnedReference_.empty() ? store_->bestRunId(t, engine_.slot()) : std::optional(pinnedReference_);
    if (!id) engine_.setReference(std::nullopt);
    else if (!engine_.reference() || engine_.reference()->id != *id) engine_.setReference(store_->loadRun(*id));
    engine_.setBestSectors(store_->bestSectors(t));
}

void App::finishRun(Run&& r) {
    const std::string id = store_->saveRun(r);
    refreshReference();
    if (seeding_) return;
    lastRun_ = std::move(r); lastRun_->trace.clear();
    if (driver_) driver_->retune();
    if (id.empty()) send("race", {{"type", "warning"}, {"text", "Не удалось сохранить заезд на диск"}});
    else send("runs", {{"runs", runList()}, {"added", id}});
}

void App::feed(const MotionSample& s) {
    if (recording_ && (recorded_.empty() || length(Vec2{s.x, s.z} - recorded_.back()) >= 4)) {
        if (!recorded_.empty() && length(Vec2{s.x, s.z} - recorded_.back()) > 200) recorded_.clear();   // teleported
        recorded_.push_back({s.x, s.z});
    }
    for (const auto& p : roads_->add(s.x, s.z)) newRoads_.push_back({p.x, p.z, p.start ? 1 : 0});
    if (pit_.phase >= PitPhase::Save) pitFeed(s); else engine_.feed(s);
    const Vec2 move = Vec2{s.x, s.z} - Vec2{car_.x, car_.z};
    const double dt = s.t - car_.t;
    if (std::abs(s.speed) > 4 && dt > 0 && dt < 0.5 && length(move) > 0.02) {
        const double angle = wrapHalfTurn(s.heading - dirToHeading(s.speed < 0 ? move * -1 : move)) * 360;
        drift_ += (angle - drift_) * std::min(1.0, dt * 8);
    } else if (std::abs(s.speed) <= 4) drift_ = 0;
    car_ = s;
}

void App::tick(double seconds) {
    link_.poll();
    if (screens_) screens_->poll();
    if (learning_) {
        if (const std::string b = input::learn(); !b.empty()) { learning_ = false; const bool cancel = b == "key:27"; send("ptt", {{"learned", cancel ? "" : b}, {"name", cancel ? "" : input::name(b)}}); talkHeld_ = true; }
    } else if (!talkButton_.empty()) {
        if (const bool down = input::held(talkButton_); down != talkHeld_) { talkHeld_ = down; send("ptt", {{"down", down}}); }
    }
    soundStep(seconds);
    if (link_.takeChange()) send("link", link_.state());
    if (libraryIn_ > 0 && (libraryIn_ -= seconds) <= 0) { libraryIn_ = -1; if (link_.ready()) askDriver("library", "library", Json::object()); }
    std::vector<MotionSample> samples;
    if (driver_ && !viewed_) {}                             // the demo begins when there is somebody to watch, however long loading takes
    else if (driver_) {
        demoDebt_ = std::min(demoDebt_ + seconds, 0.5);
        for (; demoDebt_ >= 1 / 60.0; demoDebt_ -= 1 / 60.0) {
            const Phase p = engine_.phase();
            // The demo driver knows only its own start box; elsewhere it just laps.
            const bool ownTrack = engine_.track() && !engine_.track()->gates.empty() && engine_.track()->gates[0].id == "demo0";
            const bool wait = ownTrack && engine_.track()->standingStart && (p == Phase::Approach || p == Phase::Staged || p == Phase::Lights);
            double before = 4, side = 0;
            if (ownTrack) {
                const Track& t = *engine_.track();
                before = t.grid.first + engine_.slot() * t.grid.spacing;
                side = t.grid.slots < 2 ? 0 : t.gates[0].width / 4 * ((engine_.slot() % 2 == 0) == t.grid.poleRight ? 1 : -1);
            }
            // A guest of a race waits behind the grid until it is gathered.
            const bool guest = !wait && p != Phase::Running && room_.on() && !room_.hosting() && !recording_;
            if (guest) { before = 40; side = 0; }
            feed(driver_->step(1 / 60.0, wait || guest, !wait && !guest, before, side));
        }
        // The demo game "loads" the setup mod at once, the real one does it only on start.
        const auto [limit, differential, ratios] = std::tuple(fitted_.rpmLimit, fitted_.differential, fitted_.ratios);
        snapshot_ = driver_->snapshot();
        if (limit > 0) snapshot_.rpmLimit = float(limit);
        snapshot_.differentialRatio = float(differential);
        snapshot_.gearCount = uint32_t(std::min<size_t>(ratios.size(), kMaxGears));
        for (uint32_t i = 0; i < snapshot_.gearCount; ++i) snapshot_.gearRatios[i] = float(ratios[i]);
        engine_.setFrontAxle(frontAxle(snapshot_));
        connection_ = Connection::Live;
        if (fitted_.id.empty()) { fitted_.id = carId(snapshot_.vehicleId); demoLoadsMods(); vehicleChanged(); }
    } else if (!link_.remote()) {
        const Connection was = connection_;
        source_.files = {pathUtf8(pathFromUtf8(config_.value("gamePath", "")) / "bin" / "win_x64" / "plugins" / kPluginSideFile)};
        connection_ = source_.poll(samples, snapshot_);
        if (connection_ == Connection::Live && was != Connection::Live && was != Connection::Paused) startWorld(true);     // another profile may have other map mods
        if (connection_ == Connection::Offline && was != Connection::Offline) { engine_.connectionLost(); roads_->breakLine(); }
        if (connection_ == Connection::Live || connection_ == Connection::Paused)
        {
            const Snapshot& s = snapshot_;
            Fitted f{carId(clean(s.vehicleId)), s.rpmLimit, s.differentialRatio, {s.gearRatios, s.gearRatios + std::min(s.gearCount, kMaxGears)}};
            if (f.id != fitted_.id || f.rpmLimit != fitted_.rpmLimit || f.differential != fitted_.differential || f.ratios != fitted_.ratios) { fitted_ = std::move(f); vehicleChanged(); }
        }
        engine_.setFrontAxle(frontAxle(snapshot_));
        for (const MotionSample& s : samples) feed(s);
        if (connection_ == Connection::Live || connection_ == Connection::Paused) car_ = snapshot_.motion;
    }
    if ((sinceSetups_ += seconds) > 1) {                      // car.exe or an editor may have changed the setups
        sinceSetups_ = 0;
        std::error_code ec;
        if (const auto at = fs::last_write_time(store_->root() / "garage.json", ec); !ec && at != setupsAt_) {
            setupsAt_ = at;
            if (Json now = Json::parse(readFile(store_->root() / "garage.json").value_or(""), nullptr, false); now.is_object() && now != setups_) {
                setups_ = std::move(now);
                vehicleChanged();
                if (garage_) send("sync", {{"from", 0}, {"garage", garageState()}});
            }
        }
    }
    if ((sinceFlush_ += seconds) > 10) { sinceFlush_ = 0; roads_->flush(); }
    if (target_ && connection_ == Connection::Live && length(*target_ - Vec2{car_.x, car_.z}) < 30) {
        send("race", {{"type", "info"}, {"text", "Пилот на месте: " + targetName_}});
        setTarget(std::nullopt, "");
    }
    guideStep(seconds);
    if (!link_.remote()) { pitStep(seconds); roomStep(seconds); }
    if (world_.takeChange()) { send("world", worldState()); if (target_) findGuide(); }
    if (updater_.takeChange()) {
        send("update", updateState());
        if (updater_.state().status == Updater::Status::Ready) {
            try { if (engine_.phase() == Phase::Running || recording_) throw std::runtime_error("Обновление загружено. Закончите заезд или запись и нажмите «Обновить» ещё раз");
                  updater_.replaceAndRestart(); host_.quit(0); return; }
            catch (const std::exception& e) { send("notice", {{"text", e.what()}}); }
        }
    }
    if (selftest_.empty() && (sinceUpdateCheck_ += seconds) > 6 * 3600) { sinceUpdateCheck_ = 0; updater_.check(); }
    if ((sincePush_ += seconds) >= 0.045) { sincePush_ = 0; if (!link_.ready()) pushLive(); hud_.update(engine_, car_, connection_ == Connection::Live); }
}

static const char* connectionName(Connection c) {
    switch (c) {
    case Connection::Offline: return "offline";
    case Connection::Waiting: return "waiting";
    case Connection::Paused: return "paused";
    case Connection::Live: return "live";
    case Connection::WrongVersion: return "wrongVersion";
    }
    return "";
}

void App::pushLive() {
    Json j{{"connection", connectionName(connection_)}, {"demo", demo_}, {"race", engine_.status()}, {"recording", recording_}, {"pit", pitState()}};
    if (target_) j["target"] = {{"x", target_->x}, {"z", target_->z}, {"name", targetName_}, {"fast", guideFast_}};
    if (target_ && !guide_.empty()) { j["target"]["left"] = guideLeft_; j["target"]["ferry"] = guideFerry_; }
    if (!race_.is_null()) j["room"] = race_;
    if (Json e = eventState(); !e.is_null()) j["event"] = std::move(e);
    if (recording_) j["recordedPoints"] = recorded_.size();
    if (connection_ == Connection::Live || connection_ == Connection::Paused) {
        const Snapshot& s = snapshot_;
        const MotionSample& m = car_;
        j["car"] = {{"t", m.t}, {"x", m.x}, {"y", m.y}, {"z", m.z}, {"h", m.heading}, {"speed", m.speed}, {"rpm", m.rpm}, {"gear", m.gear},
                    {"throttle", m.throttle}, {"brake", m.brake}, {"clutch", m.clutch}, {"slip", m.slip}, {"drift", drift_}, {"steer", m.steer}, {"fuel", m.fuel}, {"damage", m.damage}};
        j["state"] = {{"vehicle", vehicleName_}, {"carId", fitted_.id}, {"setup", comparison_}, {"rpmLimit", s.rpmLimit}, {"revZones", revZones_}, {"fuelCapacity", s.fuelCapacity},
                      {"speedLimit", s.speedLimit}, {"fuelRange", s.fuelRange}, {"fuelAverage", s.fuelAverage}, {"odometer", s.odometer}, {"accel", {s.accelX, s.accelY, s.accelZ}},
                      {"oilPressure", s.oilPressure}, {"oilTemp", s.oilTemp}, {"waterTemp", s.waterTemp}, {"brakeTemp", s.brakeTemp},
                      {"airPressure", s.airPressure}, {"battery", s.battery}, {"gameMinutes", s.gameMinutes},
                      {"wear", {s.wearEngine, s.wearTransmission, s.wearCabin, s.wearChassis, s.wearWheels}},
                      {"engineOn", !!s.engineOn}, {"parkingBrake", !!s.parkingBrake}, {"lowBeam", !!s.lowBeam}, {"highBeam", !!s.highBeam}, {"leftBlinker", !!s.leftBlinker}, {"rightBlinker", !!s.rightBlinker},
                      {"hazard", !!s.hazard}, {"wipers", !!s.wipers}, {"fuelWarning", !!s.fuelWarning}, {"oilWarning", !!s.oilWarning},
                      {"waterWarning", !!s.waterWarning}, {"airWarning", !!s.airWarning}, {"batteryWarning", !!s.batteryWarning}};
        Json wheels = Json::array();
        for (uint32_t i = 0; i < std::min(s.wheelCount, kMaxWheels); ++i) {
            const WheelState& w = s.wheels[i];
            wheels.push_back({{"ground", !!w.onGround}, {"powered", !!w.powered}, {"suspension", w.suspension}, {"slip", w.slip}, {"radius", w.radius}});
        }
        j["state"]["wheels"] = std::move(wheels);
    }
    if (!newRoads_.empty()) { j["roads"] = std::move(newRoads_); newRoads_ = Json::array(); }
    send("live", j);
}

Json App::runList() const { Json a = Json::array(); for (const auto& [id, r] : store_->runs()) a.push_back(r); return a; }
Json App::trackList() const {
    Json a = Json::array();
    for (const auto& [id, t] : store_->tracks()) { Json j = t; j["problem"] = t.problem(); j["bestRun"] = store_->bestRunId(t, engine_.track() && engine_.track()->id == id ? engine_.slot() : 0).value_or(""); a.push_back(std::move(j)); }
    return a;
}

Json App::gameState() const {
    std::error_code ec;
    static constexpr const char* names[] = {"noGame", "missing", "outdated", "installed"};
    const std::string cfg = readFile(game::documents() / "config.cfg").value_or("");
    return {{"path", config_.value("gamePath", "")}, {"plugin", names[int(game::pluginState(pathFromUtf8(config_.value("gamePath", "")), pluginDll_))]},
            {"running", game::isRunning()}, {"hasConfig", !cfg.empty()},
            {"console", configVar(cfg, "g_console") == "1" && configVar(cfg, "g_developer") == "1"},
            {"textSaves", configVar(cfg, "g_save_format") == "2"}, {"mods", fs::is_regular_file(game::documents() / "mod" / Garage::kPackage, ec)}};
}

// What belongs to this copy of the program even when the rest comes from the driver.
Json App::ownState() const {
    return {{"version", PITWALL_VERSION}, {"dataDir", pathUtf8(dataDir_)}, {"selftest", selftest_}, {"lang", config_.value("lang", "ru")},
            {"ui", config_.value("ui", Json::object())}, {"update", updateState()}, {"link", link_.state()}, {"screens", screens()}, {"panels", panels()}, {"gameSound", soundWorks_}};
}

Json App::state() const {
    Json roads = Json::array();
    for (const auto& p : roads_->points()) roads.push_back({p.x, p.z, p.start ? 1 : 0});
    Json out{{"demo", demo_}, {"hud", hud_.enabled()}, {"hudAvailable", Hud::kAvailable},
            {"game", gameState()}, {"tracks", trackList()}, {"runs", runList()}, {"roads", std::move(roads)},
            {"selectedTrack", engine_.track() ? engine_.track()->id : ""}, {"pinnedReference", pinnedReference_},
            {"markers", markers()}, {"team", team()}, {"pit", pitSettings()}, {"room", room_.state()}, {"races", races()}, {"guide", pairs(guide_)}, {"world", worldState()}};
    out.update(ownState());
    return out;
}

void App::onMessage(int window, const std::string& text) {
    Json id;
    try {
        const Json m = Json::parse(text);
        id = m.at("id");
        const std::string method = m.at("method");
        const Json p = m.value("params", Json::object());
        if (window >= Link::kStep && !allowedRemotely(method)) throw std::runtime_error("Это можно сделать только на компьютере пилота");
        if (window < Link::kStep && link_.remote() && !ownBusiness(method)) {
            if (link_.ready()) { link_.request(window, id, method, p, text); return; }
            if (!worksOffline(method)) throw std::runtime_error("Нет связи с пилотом");
        }
        if (method == "runs.get") {          // stored text goes through as is: traces are large
            const auto run = store_->loadRunText(p.at("id"));
            if (!run) throw std::runtime_error("Запись заезда не найдена на диске");
            post(window, "{\"id\":" + dump(id) + ",\"result\":" + *run + "}", true);
            return;
        }
        if (method == "dev.capture" && !selftest_.empty()) {
            host_.capture(p.value("window", window), p.at("name"), [this, window, id](bool ok) { host_.post(window, dump({{"id", id}, {"result", ok}})); });
            return;
        }
        if (method == "radio.send") {                        // voice: heard by everybody but the sender
            Json d = p;
            const std::string type = d.at("type");
            if ((type != "start" && type != "voice" && type != "end") || d.value("data", "").size() > 4000 || !d.at("mhz").is_number() || d.at("talk").get<std::string>().size() > 64) throw std::runtime_error("Неверная передача");
            d["from"] = window;
            send("radio", d);
            post(window, dump({{"id", id}, {"result", true}}));
            return;
        }
        if (method == "ui.talk") { soundWindow_ = window; sound_.pass(p.at("on").get<bool>()); post(window, dump({{"id", id}, {"result", true}})); return; }
        remoteCall_ = window >= Link::kStep;
        const Json result = method.starts_with("window.") ? host_.window(window, method, p) : call(method, p);
        post(window, dump({{"id", id}, {"result", result}}), method.starts_with("map."));        // roads give way to telemetry
        sync(window, method);
    } catch (const Json::exception& e) {
        post(window, dump({{"id", id}, {"error", std::string("Неверный запрос: ") + e.what()}}));
    } catch (const std::exception& e) {
        post(window, dump({{"id", id}, {"error", e.what()}}));
    }
}

// Every window keeps its own copy of the state, so changes made in one must reach the others.
void App::sync(int from, const std::string& method) {
    const auto group = [&](const char* prefix) { return method.starts_with(prefix); };
    if (method == "panels.save" || method == "driver.panels.save") {
        host_.post(0, dump({{"event", "panels"}, {"data", {{"from", from}, {"panels", panels()}}}}));
        const Json d = driverPanels();
        link_.broadcast("driverPanels", d, dump({{"event", "driverPanels"}, {"data", d}}));
        return;
    }
    if (method == "demo.set") { send("reload", {{"from", from}}); return; }
    if (method == "roads.clear") { send("roadsCleared", {{"from", from}}); return; }
    Json d{{"from", from}};
    if (group("tracks.") || group("runs.") || method == "race.reference" || method == "race.slot") {
        d["tracks"] = trackList();
        d["selectedTrack"] = engine_.track() ? engine_.track()->id : "";
        d["pinnedReference"] = pinnedReference_;
        if (group("runs.")) d["runs"] = runList();
    } else if (method == "markers.save") d["markers"] = markers();
    else if (method == "team.save") d["team"] = team();
    else if (method == "ui.set") d["ui"] = config_.value("ui", Json::object());
    else if (group("garage.") && method != "garage.state") d["garage"] = garageState();
    else if (method == "pit.save") d["pit"] = pitSettings();
    else if (method == "pit.hud") d["hud"] = hud_.enabled();
    else if (method == "game.setPath" || method == "game.installPlugin" || method == "game.removePlugin" || method == "game.configure") d["game"] = gameState();
    else return;
    send("sync", d);
}

Json App::markers() const {
    const Json j = Json::parse(readFile(store_->root() / "markers.json").value_or("[]"), nullptr, false);
    return j.is_array() ? j : Json::array();
}

Json App::team() const { Json t = team_; t["totals"] = teamTotals(t); return t; }
void App::saveTeam(const Json& change) {
    Json next = team_;
    for (const char* k : {"entries", "teams", "people", "self"}) if (change.contains(k)) next[k] = change[k];
    next = checkedTeam(next);
    for (Json& t : next["teams"]) t["key"] = t["key"] == "" ? newLinkKey() : parseInvite("0.0.0.0 " + t["key"].get<std::string>()).key;
    if (!writeFileAtomic(store_->root() / "team.json", dump(next))) throw std::runtime_error("Не удалось сохранить журнал команды");
    team_ = std::move(next);
}
std::string App::author() const { return !remoteCall_ && config_.value("ui", Json::object()).value("role", "") == "driver" ? "driver" : "engineer"; }

// Editing the selected track must reach race control; cosmetic edits keep it armed.
void App::applyTrack(const Track& t) {
    if (!engine_.track() || engine_.track()->id != t.id) return;
    const bool armed = engine_.phase() != Phase::Idle && engine_.phase() != Phase::NoTrack;
    engine_.setTrack(t); pinnedReference_.clear(); refreshReference();
    if (armed) engine_.arm();
}

Json App::call(const std::string& method, const Json& p) {
    if (method == "state") { viewed_ = true; return state(); }

    if (method == "library") return {{"demo", demo_}, {"tracks", trackList()}, {"runs", runList()}, {"markers", markers()}, {"selectedTrack", engine_.track() ? engine_.track()->id : ""}};

    // ---- the driver on another computer
    if (method == "link.listen") {
        const std::string mode = p.at("mode");
        Json& l = config_["link"];
        if (p.value("newKey", false)) l["key"] = newLinkKey();
        if (link_.remote()) { link_.disconnect(); l["invite"] = ""; openLibrary(config_.value("demo", false)); send("reload", {{"from", 0}}); }
        try { link_.listen(mode, uint16_t(l.value("port", int(kLinkPort))), l["key"]); } catch (...) { l["listen"] = "off"; saveConfig(); throw; }
        l["listen"] = mode; saveConfig();
        return link_.state();
    }
    if (method == "link.connect") {
        if (engine_.phase() == Phase::Running || recording_) throw std::runtime_error("Сначала закончите заезд или запись маршрута");
        link_.connect(p.at("invite"));
        config_["link"]["invite"] = p.at("invite"); config_["link"]["listen"] = "off"; saveConfig();
        openLibrary(false);
        send("reload", {{"from", 0}});
        return link_.state();
    }
    if (method == "link.test") {                                // a second window that plays the engineer on the same computer
        if (link_.state()["listen"] == "off") call("link.listen", {{"mode", "pc"}});
        const Json invites = link_.state()["invites"];
        host_.launch(dataDir_ / "engineer", link_.state()["listen"] == "pc" ? invites.at(0).get<std::string>() : makeInvite("127.0.0.1", uint16_t(config_["link"].value("port", int(kLinkPort))), config_["link"]["key"]));
        return link_.state();
    }

    // ---- phones
    if (method == "screens.set") {
        Json& c = config_["screens"];
        if (p.value("newKey", false)) { c["key"] = newLinkKey(); c["devices"] = Json::object(); }
        c["on"] = p.value("on", c.value("on", false));
        try { startScreens(); } catch (...) { c["on"] = false; saveConfig(); send("screens", screens()); throw; }
        saveConfig(); send("screens", screens());
        return screens();
    }
    if (method == "screens.layout") {
        const std::string id = p.at("id"), layout = p.at("layout");
        Json& all = config_["screens"]["devices"];
        const Json own = panels();
        if (!all.contains(id) || !(knownLayout(layout) || std::any_of(own.begin(), own.end(), [&](const Json& q) { return q["id"] == layout; }))) throw std::runtime_error("Такого устройства нет");
        all[id]["layout"] = layout; saveConfig(); showLayout(id); send("screens", screens());
        return screens();
    }
    if (method.starts_with("driver.")) {                        // only from the engineer, and only these
        if (!remoteCall_) throw std::runtime_error("Нет связи с пилотом");
        if (method == "driver.panels") return driverPanels();
        if (method == "driver.panels.save") return call("panels.save", p);
        if (method == "driver.screens.layout") { call("screens.layout", p); return driverPanels(); }
        throw std::runtime_error("Это можно сделать только на компьютере пилота");
    }
    if (method == "panels.save") {
        const Json all = checkedPanels(p.at("panels"));
        if (!writeFileAtomic(dataDir_ / "panels.json", dump(all))) throw std::runtime_error("Не удалось сохранить панели");
        showLayout("");
        return true;
    }
    if (method == "screens.forget") {                           // comes back when it connects again; a new code keeps it out
        config_["screens"]["devices"].erase(p.at("id").get<std::string>()); saveConfig(); send("screens", screens());
        return screens();
    }

    // ---- tracks
    if (method == "tracks.put") {                               // the engineer has edited it without a connection
        const Track t = p.at("track").get<Track>();
        if (!store_->putTrack(t)) throw std::runtime_error("Не удалось записать файл трассы");
        applyTrack(t);
        return true;
    }
    if (method == "tracks.save") {
        Track t = p.at("track").get<Track>();
        const Track saved = store_->saveTrack(t);
        applyTrack(saved);
        return {{"id", saved.id}, {"tracks", trackList()}};
    }
    if (method == "tracks.delete") {
        const std::string id = p.at("id");
        if (engine_.track() && engine_.track()->id == id) selectTrack("");
        store_->deleteTrack(id);
        return {{"tracks", trackList()}};
    }
    if (method == "tracks.select") { engine_.setSlot(0); selectTrack(p.at("id")); return true; }

    // ---- path recording
    if (method == "record.start") { recorded_.clear(); recording_ = true; return true; }
    if (method == "record.stop") {
        recording_ = false;
        Json a = Json::array();
        for (const Vec2& v : recorded_) a.push_back({v.x, v.z});
        return a;
    }

    // ---- race control
    if (method == "race.arm") {
        if (engine_.track() && !engine_.track()->problem().empty()) throw std::runtime_error(engine_.track()->problem());
        if (!engine_.track()) throw std::runtime_error("Сначала выберите трассу");
        if (eventState().is_object() && told_.value("state", "") == "gather" && joined_ == told_["id"].get<std::string>() && engine_.track()->id == eventTrack_ && engine_.armTogether()) return true;     // back to the common start
        engine_.arm(); return true;
    }
    if (method == "race.stop") { engine_.stop(); return true; }
    if (method == "race.autoRearm") { engine_.autoRearm = p.at("on"); config_["autoRearm"] = engine_.autoRearm; saveConfig(); return true; }
    if (method == "race.slot") {
        if (engine_.phase() == Phase::Running) throw std::runtime_error("Сначала закончите заезд");
        if (engine_.together()) throw std::runtime_error("Место на решётке назначила гонка");
        engine_.setSlot(p.at("slot")); refreshReference();
        return {{"tracks", trackList()}};
    }
    if (method == "race.reference") { pinnedReference_ = p.at("id"); refreshReference(); return true; }

    // ---- runs
    if (method == "runs.delete") {
        Json failed = Json::array();
        for (const std::string id : p.at("ids")) if (!store_->deleteRun(id)) failed.push_back(id);
        refreshReference();
        return {{"runs", runList()}, {"tracks", trackList()}, {"failed", failed}};
    }
    if (method == "runs.restore") {
        for (const std::string id : p.at("ids")) store_->restoreRun(id);
        refreshReference();
        return {{"runs", runList()}, {"tracks", trackList()}};
    }
    if (method == "runs.comment") { if (!store_->setComment(p.at("id"), p.at("text"))) throw std::runtime_error("Не удалось сохранить комментарий"); return true; }

    // ---- cars and setups
    if (method == "garage.state") { if (!garage_) scanGarage(); return garageState(); }
    if (method == "garage.scan") { scanGarage(); return garageState(); }
    if (method == "garage.addFolder") {
        const fs::path f = host_.pickFolder();
        if (f.empty()) return garageState();
        Json list = config_.value("modFolders", Json::array());
        if (std::find(list.begin(), list.end(), Json(pathUtf8(f))) == list.end()) list.push_back(pathUtf8(f));
        config_["modFolders"] = list; saveConfig(); scanGarage();
        return garageState();
    }
    if (method == "garage.removeFolder") {
        Json list = Json::array();
        for (const Json& f : config_.value("modFolders", Json::array())) if (f != p.at("path")) list.push_back(f);
        config_["modFolders"] = list; saveConfig(); scanGarage();
        return garageState();
    }
    if (method == "garage.save") {                             // all setups of one car
        Json next = setups_;
        Json entry = checkedEntry(p);
        const std::string car = p.at("car");
        keepHistory(next.value("cars", Json::object()).value(car, Json::object()), entry, author(), nowIso());
        next["cars"][car] = std::move(entry);
        if (!writeFileAtomic(store_->root() / "garage.json", dump(next))) throw std::runtime_error("Не удалось сохранить настройки машины");
        setups_ = std::move(next);
        vehicleChanged();
        return garageState();
    }
    if (method.starts_with("garage.preset.")) {                // setups that belong to no car
        Json next = setups_, missing = Json::array();
        if (!next["presets"].is_array()) next["presets"] = Json::array();
        Json& list = next["presets"];
        const auto find = [&](const Json& in, const std::string& id) -> const Json& { for (const Json& s : in) if (s["id"] == id) return s; throw std::runtime_error("Настройка не найдена"); };
        if (method == "garage.preset.save") {
            const std::string car = p.at("car");
            const Json& s = find(next.at("cars").at(car).at("setups"), p.at("setup"));
            if (!garage_) scanGarage();
            const auto it = garage_->cars().find(car);
            const Json preset{{"id", newId()}, {"name", p.at("name").get<std::string>()}, {"from", it == garage_->cars().end() ? car : clean(it->second.name)}, {"by", author()}, {"at", nowIso()}, {"values", presetValues(s["values"])}};
            list.push_back(preset);
        } else if (method == "garage.preset.delete") {
            Json left = Json::array();
            for (const Json& s : list) if (s["id"] != p.at("id")) left.push_back(s);
            list = left;
        } else if (method == "garage.preset.apply") {               // becomes a new setup of the car, in use at once
            if (!garage_) scanGarage();
            const std::string car = p.at("car");
            const auto it = garage_->cars().find(car);
            if (it == garage_->cars().end()) throw std::runtime_error("Мода этой машины нет в папках");
            const Json preset = find(list, p.at("id")), values = presetFor(preset["values"], *garage_, it->second, p.at("parts"), missing);
            if (values.empty() && !missing.empty()) throw std::runtime_error("Этой машине из пресета ничего не подходит");
            Json& e = next["cars"][car];
            if (!e.is_object()) e = {{"active", ""}, {"setups", Json::array()}};
            const std::string id = newId();
            e["setups"].push_back({{"id", id}, {"name", preset["name"]}, {"values", values}, {"history", Json::array()}});
            e["active"] = id;
        } else throw std::runtime_error("Неизвестный метод " + method);
        if (!writeFileAtomic(store_->root() / "garage.json", dump(next))) throw std::runtime_error("Не удалось сохранить настройки машины");
        setups_ = std::move(next);
        vehicleChanged();
        Json out = garageState(); out["missing"] = missing;
        return out;
    }
    if (method == "garage.install") {
        if (!garage_) scanGarage();
        const fs::path folder = modFolders().front();
        std::error_code ec;
        if (!demo_ && !fs::is_directory(folder.parent_path(), ec)) throw std::runtime_error("Запустите игру один раз, чтобы она создала свою папку в документах");
        const std::string before = setups_.value("physicsCar", "");
        if (p.contains("car")) setups_["physicsCar"] = p["car"];
        try {
            const std::string mod = setupPackage(*garage_, setups_);
            const fs::path file = folder / Garage::kPackage;
            // Without setups the package stays, empty: the game complains when a mod it has turned on is gone.
            if (!writeFileAtomic(file, mod.empty() ? Garage::emptyPackage() : mod)) throw std::runtime_error("Мод занят игрой. Выйдите из профиля в главное меню и повторите. Если не поможет, закройте игру");
        } catch (...) { setups_["physicsCar"] = before; throw; }
        writeFileAtomic(store_->root() / "garage.json", dump(setups_));
        if (demo_) { demoLoadsMods(); vehicleChanged(); }
        return garageState();
    }

    // ---- pit
    if (method == "pit.message") {
        const std::string text = p.at("text").get<std::string>().substr(0, 400);
        if (p.value("from", "") == "driver") { send("race", {{"type", "pit"}, {"text", "Пилот: " + text}}); return true; }
        if (hud_.enabled()) hud_.message(p.at("text"), std::clamp(p.value("seconds", 6.0), 1.0, 60.0));
        send("race", {{"type", "pit"}, {"text", "Инженер: " + text}, {"say", text}});
        return true;
    }
    if (method == "pit.save") {
        const PitRules rules = pitRulesFrom(p.value("rules", pitRulesJson(pit_.rules)));
        const PitOrder order = pitOrderFrom(p.value("order", pitOrderJson(pit_.order)));
        if (!writeFileAtomic(store_->root() / "pit.json", dump({{"rules", pitRulesJson(rules)}, {"order", pitOrderJson(order)}}))) throw std::runtime_error("Не удалось сохранить правила пит-стопа");
        pit_.rules = rules; pit_.order = order;
        return pitSettings();
    }
    if (method == "pit.call") { pitCall(p.value("on", true)); return true; }
    if (method == "pit.begin") { pitBegin(); return true; }
    if (method == "pit.latest") { pit_.any = true; return true; }     // the driver has saved before the work was ordered
    if (method == "pit.cancel") { pitCancel(); return true; }
    if (method == "pit.hud") { hud_.setEnabled(p.at("on")); config_["hud"] = hud_.enabled(); saveConfig(); return true; }
    if (method == "pit.target") {                              // no coordinates: cancel
        if (!p.contains("x")) setTarget(std::nullopt, "");
        else setTarget(Vec2{p.at("x"), p.at("z")}, p.value("name", "Точка на карте"), p.value("fast", false));
        return true;
    }
    if (method == "game.command") {
        // Only known variables with numeric arguments may be typed into the console.
        static const std::vector<std::string> allowed{"g_set_time", "g_set_weather", "g_traffic", "g_police", "g_fatigue", "g_fuel_simulation", "g_truck_stability"};
        std::vector<std::string> out;
        for (const std::string c : p.at("commands")) {
            const std::string name = c.substr(0, c.find(' '));
            if (std::find(allowed.begin(), allowed.end(), name) == allowed.end() ||
                c.find_first_not_of("0123456789. ", name.size()) != std::string::npos) throw std::runtime_error("Недопустимая команда: " + c);
            out.push_back(c);
        }
        if (!gameState().at("console").get<bool>()) throw std::runtime_error("Сначала включите консоль игры");
        game::sendConsole(out);
        return true;
    }

    // ---- game installation
    if (method == "game.state") return gameState();
    if (method == "game.timing") { const auto r = engine_.timing().result(); return {{"frames", r.frames}, {"frameMs", r.frameMs}, {"errorMs", r.errorMs}, {"longestGapMs", r.longestGapMs}}; }
    if (method == "game.browse") { const fs::path f = host_.pickFolder(); return f.empty() ? Json() : Json(pathUtf8(f)); }
    if (method == "game.detect") return pathUtf8(game::locate());
    if (method == "game.setPath") {
        const fs::path path = pathFromUtf8(p.at("path"));
        if (!game::isGameFolder(path)) throw std::runtime_error("В этой папке нет bin\\win_x64\\eurotrucks2.exe");
        config_["gamePath"] = pathUtf8(path); saveConfig();
        startWorld();
        return gameState();
    }
    if (method == "game.installPlugin") { game::installPlugin(pathFromUtf8(config_.value("gamePath", "")), pluginDll_); return gameState(); }
    if (method == "game.removePlugin") { game::removePlugin(pathFromUtf8(config_.value("gamePath", ""))); return gameState(); }
    if (method == "game.configure") {
        if (game::isRunning()) throw std::runtime_error("Закройте игру: при выходе она перезапишет настройки");
        const fs::path file = game::documents() / "config.cfg";
        const auto cfg = readFile(file);
        if (!cfg) throw std::runtime_error("Файл config.cfg не найден. Запустите игру один раз и закройте её");
        std::vector<std::pair<std::string, std::string>> vars;
        if (p.contains("console")) for (const char* v : {"g_console", "g_developer"}) vars.push_back({v, p["console"].get<bool>() ? "1" : "0"});
        if (p.value("textSaves", false)) vars.push_back({"g_save_format", "2"});
        std::error_code ec;
        fs::path backup = file; backup += ".pitwall.bak";
        fs::copy_file(file, backup, fs::copy_options::skip_existing, ec);
        if (!fs::exists(backup, ec) || !writeFileAtomic(file, setConfigVars(*cfg, vars))) throw std::runtime_error("Не удалось изменить config.cfg");
        return gameState();
    }

    // ---- money and level
    if (method == "saves.list") return {{"running", game::isRunning()}, {"profiles", listProfiles(game::documents())}};
    if (method == "saves.levelXp") return levelToXp(std::clamp(p.at("level").get<int>(), 0, 1000));
    if (method == "saves.apply") {
        std::optional<int64_t> money, xp;
        if (p.contains("money") && !p["money"].is_null()) money = std::clamp<int64_t>(p["money"].get<int64_t>(), 0, 999'999'999'999);
        if (p.contains("level") && !p["level"].is_null()) xp = levelToXp(std::clamp(p["level"].get<int>(), 0, 1000));
        if (!money && !xp) throw std::runtime_error("Укажите деньги или уровень");
        applySave(game::documents(), p.at("path"), money, xp);
        return listProfiles(game::documents());
    }

    // ---- map markers and interface preferences
    if (method == "markers.save") {
        Json out = Json::array();
        for (const Json& m : p.at("markers"))
            out.push_back({{"id", m.at("id").get<std::string>()}, {"name", m.at("name").get<std::string>()}, {"kind", m.value("kind", "")}, {"x", m.at("x").get<double>()}, {"z", m.at("z").get<double>()}});
        if (!writeFileAtomic(store_->root() / "markers.json", dump(out))) throw std::runtime_error("Не удалось сохранить метки");
        pit_.marks = out;
        return true;
    }
    if (method == "team.save") { saveTeam(p); return team(); }

    // ---- several drivers in one race
    if (method == "room.host" || method == "room.join" || method == "room.leave") {
        Json& r = config_["room"];
        if (method == "room.host") { r["mode"] = p.at("mode") == "pc" ? "pc" : "net"; if (p.value("newKey", false)) r["key"] = newLinkKey(); }
        else if (method == "room.join") { r["invite"] = p.at("invite"); r["mode"] = "join"; }
        else r["mode"] = "off";
        startRoom(); saveConfig();
        return room_.state();
    }
    if (method.starts_with("room.")) return eventCall(method, p);
    if (method == "ui.set") { if (!config_["ui"].is_object()) config_["ui"] = Json::object(); config_["ui"].update(p); saveConfig(); readTalkButton(); if (p.contains("h12")) showLayout(""); return true; }
    if (method == "ui.learn") { if ((learning_ = p.at("on").get<bool>())) input::startLearning(); return true; }

    // ---- updates
    if (method == "update.check") { updater_.check(); return updateState(); }
    if (method == "update.install") {
        if (engine_.phase() == Phase::Running || recording_) throw std::runtime_error("Сначала закончите заезд или запись маршрута");
        if (updater_.state().status == Updater::Status::Ready) { updater_.replaceAndRestart(); host_.quit(0); return true; }
        updater_.download();
        return updateState();
    }

    if (method == "lang.set") {
        const std::string l = p.at("lang");
        if (l != "ru" && l != "en") throw std::runtime_error("Неизвестный язык");
        config_["lang"] = l; saveConfig(); hud_.setEnglish(english());
        send("lang", {{"lang", l}});
        showLayout("");
        return true;
    }

    // ---- misc
    if (method == "demo.set" && link_.remote()) throw std::runtime_error("Это можно сделать только на компьютере пилота");
    if (method == "demo.set") { const bool on = p.at("on"); config_["demo"] = on; openLibrary(on); return state(); }
    if (method == "roads.clear") { roads_->clear(); return true; }
    if (method == "map.tiles") {
        const auto g = world_.graph();
        Json out = Json::array();
        if (p.at("tiles").size() > 64) throw std::runtime_error("Слишком много точек");
        if (g) for (const Json& q : p.at("tiles")) { const int x = q.at(0), z = q.at(1); out.push_back({x, z, base64(g->packTile(x, z))}); }
        return {{"tiles", out}};
    }
    if (method == "map.overview") { const auto g = world_.graph(); return {{"data", g ? base64(g->packOverview()) : ""}}; }
    if (method == "roads.route") {                             // the way through the points along known roads
        std::vector<Vec2> points;
        for (const Json& q : p.at("points")) points.push_back({q.at(0), q.at(1)});
        if (points.size() > 200) throw std::runtime_error("Слишком много точек");
        Json legs = Json::array();
        for (const RouteLeg& l : route(points, p.value("closed", false), p.value("fast", false))) legs.push_back({{"path", pairs(l.path)}, {"length", l.length}, {"onRoad", l.onRoad}, {"ferry", l.ferry}});
        return {{"legs", legs}};
    }
    if (method == "file.save") {
        const fs::path f = host_.pickFile(p.at("name"), true);
        if (f.empty()) return false;
        if (!writeFileAtomic(f, p.at("text"))) throw std::runtime_error("Не удалось записать файл");
        return true;
    }
    if (method == "file.open") {
        const fs::path f = host_.pickFile("", false);
        if (f.empty()) return nullptr;
        const auto data = readFile(f);
        if (!data) throw std::runtime_error("Не удалось прочитать файл");
        return *data;
    }
    if (method == "dev.hud" && !selftest_.empty()) {
        if (p.contains("message")) hud_.message(p["message"], 5);
        if (p.contains("target")) { engine_.stop(); setTarget(Vec2{p["target"][0], p["target"][1]}, p["target"][2]); }
        std::error_code ec; fs::create_directories(dataDir_ / "shots", ec);
        hud_.saveNextFrame((dataDir_ / "shots" / (p.at("name").get<std::string>() + ".png")).wstring());
        return true;
    }
    if (method == "dev.quit" && !selftest_.empty()) {
        writeFileAtomic(dataDir_ / "selftest.json", p.dump(1));
        host_.quit(p.value("ok", false) ? 0 : 1);
        return true;
    }
    throw std::runtime_error("Неизвестный метод " + method);
}
}
