#pragma once
// Application service: owns the state, connects telemetry, race control, storage and UI.
// The UI calls methods by name (see docs/API.md); the host provides window services.
#include <functional>
#include <memory>
#include "demo.h"
#include "hud.h"
#include "store.h"
#include "telemetry_source.h"

namespace pitwall {

struct Host {
    std::function<void(const std::string&)> post;                       // JSON text to the UI
    std::function<fs::path()> pickFolder;
    std::function<fs::path(const std::string& name, bool save)> pickFile;
    std::function<void(const std::string& name, std::function<void(bool)>)> capture;
    std::function<void(int)> quit;
};

class App {
public:
    App(Host host, fs::path dataDir, std::string pluginDll, bool demo, std::string selftest);
    void onMessage(const std::string& text);
    void tick(double seconds);                                          // seconds since the previous tick

private:
    Json call(const std::string& method, const Json& p);
    void send(const char* event, const Json& data);
    void openLibrary(bool demo);
    void seedDemo();
    void selectTrack(const std::string& id);
    void refreshReference();
    void finishRun(Run&& r);
    void feed(const MotionSample& s);
    void pushLive();
    void saveConfig();
    Json state() const;
    Json gameState() const;
    Json runList() const;
    Json trackList() const;

    Host host_;
    fs::path dataDir_;
    std::string pluginDll_;
    std::string selftest_;                                              // not empty: automated check is running
    bool demo_ = false, seeding_ = false;
    Json config_;
    std::unique_ptr<Store> store_;
    std::unique_ptr<RoadMap> roads_;
    RaceEngine engine_;
    ShmSource source_;
    std::unique_ptr<DemoDriver> driver_;
    Hud hud_;

    Connection connection_ = Connection::Offline;
    Snapshot snapshot_{};
    MotionSample car_{};
    std::string pinnedReference_;                                       // chosen by the engineer
    double demoDebt_ = 0, sincePush_ = 0, sinceFlush_ = 0;
    bool recording_ = false;
    std::vector<Vec2> recorded_;
    Json newRoads_ = Json::array();
};
}
