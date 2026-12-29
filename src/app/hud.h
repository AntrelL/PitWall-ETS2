#pragma once
// Click-through overlay for the driver: start guidance, lights, delta, next gate, pit messages.
#include <string>
#include "race_engine.h"
struct HWND__;

namespace pitwall {
class Hud {
public:
    ~Hud();
    void setEnabled(bool on);
    bool enabled() const { return enabled_; }
    // Writes the next rendered frame to a PNG; works without showing the window (self-test).
    void saveNextFrame(std::wstring file) { startGraphics(); dump_ = std::move(file); }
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
    std::wstring message_, dump_;
};
}
