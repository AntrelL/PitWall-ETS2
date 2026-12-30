#pragma once
// Application service: owns the state, connects telemetry, race control, storage and UI.
// The UI calls methods by name (see docs/API.md); the host provides window services.
#include <functional>
#include <memory>
#include "demo.h"
#include "game_graph.h"
#include "game_sound.h"
#include "garage.h"
#include "hud.h"
#include "link.h"
#include "pit_stop.h"
#include "race_event.h"
#include "room.h"
#include "updater.h"
#include "store.h"
#include "screens.h"
#include "road_graph.h"
#include "telemetry_source.h"

namespace pitwall {

struct Host {
    std::function<void(int window, const std::string&)> post;           // JSON text to the UI, 0 = every window
    std::function<Json(int window, const std::string& method, const Json&)> window;   // methods window.*
    std::function<fs::path()> pickFolder;
    std::function<fs::path(const std::string& name, bool save)> pickFile;
    std::function<void(int window, const std::string& name, std::function<void(bool)>)> capture;
    std::function<void(int)> quit;
    std::string phonePage;                                             // the whole page for phones
    std::function<void(const fs::path& data, const std::string& invite)> launch;   // a second copy of the program
};

class App {
public:
    App(Host host, fs::path dataDir, std::string pluginDll, bool demo, std::string selftest, const std::string& invite);
    void onMessage(int window, const std::string& text);
    void tick(double seconds);                                          // seconds since the previous tick

    // Positions and pages of all windows, owned by the host.
    bool english() const { return config_.value("lang", "") == "en"; }
    Json layout() const { return config_.value("windows", Json::array()); }
    void setLayout(Json windows) { if (config_.value("windows", Json()) != windows) { config_["windows"] = std::move(windows); saveConfig(); } }

private:
    Json call(const std::string& method, const Json& p);
    void post(int window, const std::string& text, bool bulk = false);  // also to the windows of engineers
    void sync(int from, const std::string& method);                     // tells every window what has changed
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
    Json ownState() const;
    Json gameState() const;
    Json runList() const;
    Json trackList() const;
    Json markers() const;
    Json team() const;                                                  // entries and totals
    std::string author() const;                                         // of the request being answered: engineer or driver
    bool remoteCall_ = false;
    // ---- race of several drivers, race.cpp
    Room room_;
    Json team_ = Json::object();                                        // team.json
    Json race_;                                                         // table of the drivers, null without a room
    std::optional<Run> lastRun_;                                        // on this track, without the trace: the result stays in the table
    double sinceRoom_ = 0;
    Json selfPerson() const;                                            // empty when nobody is chosen
    Json ownTeam() const;
    void startRoom();                                                   // throws when the port is busy
    Json publicRecord() const;
    void roomStep(double seconds);
    // ---- common start and results, event.cpp
    std::unique_ptr<RaceEvent> event_;                                  // only where the race is held
    int eventVersion_ = 0;
    Json told_;                                                         // newest message about the race, the same for the host and the guests
    std::string joined_, eventTrack_, eventSeen_, eventProblem_, resultSeen_;
    int eventSlot_ = -1;
    bool started_ = false;
    std::string eventTrack(const Json& given);
    void eventStep();
    Json eventState() const;
    Json eventCall(const std::string& method, const Json& p);
    Json races() const;
    void saveResult(const Json& given);
    void saveTeam(const Json& change);                                  // fields that are left out stay
    // ---- pit stop, pit.cpp
    enum class PitPhase { Idle, Called, Save, Load };
    struct PitBox { std::string name; Vec2 at; double distance = 0; };
    struct Pit {
        PitRules rules; PitOrder order;                                 // pit.json
        Json marks = Json::array();
        PitPhase phase = PitPhase::Idle;
        std::optional<PitBox> box;                                      // the closest one
        bool inBox = false;
        double tick = 0, standing = 0, perLap = 0;
        // Fixed when the work begins.
        PitPlan plan; PitOrder doing; double tank = -1; MotionSample from{};
        fs::file_time_type since{}, seen{}, written{};                  // the save has to be newer than "since"; what was seen a second ago; what we have written
        bool any = false, fitted = false, saved = false, away = false;  // any: take the newest save whatever its age; away: the game was gone
        std::optional<MotionSample> back;                               // first frame after loading
        std::string error, save;
    } pit_;
    void pitRead();
    Json pitSettings() const;
    std::optional<PitBox> pitBox() const;
    double fuelPerLap() const;                                          // 0 = not known
    PitPlan pitPlan() const;
    Json pitState() const;
    void pitSay(const std::string& text);
    void pitCall(bool on);
    void pitBegin();
    void pitCancel();
    void pitWork();
    void pitStep(double seconds);
    void pitFeed(const MotionSample& s);
    void pitEnd(bool done, const MotionSample& s, double seconds);
    Json updateState() const;
    std::vector<fs::path> modFolders() const;                           // the first one belongs to the game
    void scanGarage();
    Json garageState() const;
    void vehicleChanged();
    Json zonesNow() const;
    void demoLoadsMods();
    void setTarget(std::optional<Vec2> at, const std::string& name, bool fast = false);
    const RoadGraph& graph();                                           // of the driven roads known now
    std::vector<RouteLeg> route(const std::vector<Vec2>& points, bool closed, bool fast);          // on the roads of the game, otherwise on driven ones
    void startWorld(bool driving = false);                              // reads the roads of the game and its map mods unless this is done
    Json worldState() const;
    GameWorld world_;
    void findGuide();                                                   // the way from the car to the target
    void guideStep(double seconds);
    void applyTrack(const Track& t);                                    // a saved track reaches race control
    void startLink(const std::string& invite);
    void startScreens();                                                // throws when the port is busy
    Json screens() const;
    Json panels() const;                                                // templates made in the editor
    Json driverPanels() const;                                          // for the engineer: panels and devices, without the key of the phones
    void showLayout(const std::string& device);                         // empty = all devices
    void toScreens(const std::string& event, const Json& data);
    std::unique_ptr<Screens> screens_;
    void linkAnswer(int window, const std::string& method, const Json& params, const std::string& text);
    void linkEvent(const std::string& text);
    Json radio() const;                                                 // settings of the radio on this computer
    void readTalkButton();
    void soundStep(double seconds);                                                   // the sound of the game goes to the window with the radio
    GameSound sound_;
    int soundWindow_ = 0;
    bool soundWorks_ = false;
    double sinceSound_ = 1;
    std::string talkButton_;
    bool talkHeld_ = false, learning_ = false;
    fs::file_time_type setupsAt_{};
    double sinceSetups_ = 0;
    void askDriver(const std::string& id, const std::string& method, const Json& params);
    void takeLibrary(const Json& d);                                    // keeps a copy of the driver's tracks and runs
    void fetchRuns();
    void updatePlugin();                                                // after an update of the program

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
    Updater updater_;
    double sinceUpdateCheck_ = 0;
    Link link_;
    double libraryIn_ = -1;                         // seconds until the library is compared with the driver's
    std::map<std::string, Json> missingRuns_;       // summaries of the runs still to be copied
    bool fetching_ = false;
    std::optional<Vec2> target_;                    // where the engineer sends the driver
    std::string targetName_;
    std::unique_ptr<RoadGraph> graph_;
    size_t graphPoints_ = 0;                        // roads the graph was made of
    bool guideFast_ = false, guideFerry_ = false;
    std::vector<Vec2> guide_;                       // along known roads to the target; empty: straight
    double guideLeft_ = 0, sinceGuide_ = 0;

    Connection connection_ = Connection::Offline;
    Snapshot snapshot_{};
    MotionSample car_{};
    std::unique_ptr<Garage> garage_;                                    // null until somebody needs it
    Json setups_ = Json::object();                                      // garage.json
    Fitted fitted_;                                                     // the vehicle the game reports
    std::string vehicleName_;
    Json comparison_ = Json::object();
    double drift_ = 0;                                                  // degrees between the nose and the movement, positive = nose to the left
    std::string pinnedReference_;                                       // chosen by the engineer
    Json revZones_ = Json::array();                        // of the car the driver is in: [green, yellow, red]
    bool viewed_ = false;                                  // a window has asked for the state
    double demoDebt_ = 0, sincePush_ = 0, sinceFlush_ = 0;
    bool recording_ = false;
    std::vector<Vec2> recorded_;
    Json newRoads_ = Json::array();
};
}
