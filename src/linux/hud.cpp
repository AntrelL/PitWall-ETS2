// There is no window over the game on Linux yet; the voice of the radio does this work.
#include "hud.h"
#include <stdexcept>
namespace pitwall {
Hud::~Hud() = default;
void Hud::setEnabled(bool on) { if (on) throw std::runtime_error("На Linux HUD пока нет: пользуйтесь рацией с подсказками"); }
void Hud::startGraphics() {}
void Hud::create() {}
void Hud::hide() {}
void Hud::message(const std::string&, double) {}
void Hud::update(const RaceEngine&, const MotionSample&, bool) {}
}
