#pragma once
// Click-through overlay for the driver: start guidance, lights, delta, next gate, pit messages.
#include <optional>
#include <string>
#include "race_engine.h"
struct HWND__;

namespace pitwall {
class Hud {
public:
#ifdef _WIN32
    static constexpr bool kAvailable = true;
#else
    static constexpr bool kAvailable = false;
#endif
    ~Hud();
    void setEnabled(bool on);
    void setEnglish(bool on) { english_ = on; }
    bool enabled() const { return enabled_; }
    // Writes the next rendered frame to a PNG; works without showing the window (self-test).
    void saveNextFrame(std::wstring file) { startGraphics(); dump_ = std::move(file); }
    // A place on the map the engineer sends the driver to; shown while no race is on.
    void setTarget(std::optional<Vec2> at, const std::string& name) { target_ = at; targetName_ = name; }
    // Along a known road: where the arrow points and the distance left; nothing = straight to the target.
    void setGuide(std::optional<Vec2> aim, double left) { aim_ = aim; left_ = left; }
    void message(const std::string& text, double seconds);
    // Called about 20 times a second.
    void update(const RaceEngine& engine, const MotionSample& car, bool live);
private:
    void startGraphics();
    void create();
    void hide();
    bool enabled_ = false, visible_ = false;
    HWND__* hwnd_ = nullptr;
    unsigned long long gdiplus_ = 0, messageUntil_ = 0, goUntil_ = 0;
    bool wasLights_ = false;
    std::optional<Vec2> target_, aim_;
    double left_ = 0;
    std::string targetName_;
    std::wstring message_, dump_;
    bool english_ = false;
};
}
