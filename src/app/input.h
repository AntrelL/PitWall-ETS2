#pragma once
// The talk button: a key or a button of a wheel, read while another program has the focus.
#include <string>

namespace pitwall::input {
// Buttons are written "key:87" (Windows virtual key) or "joy:0:4" (device, button from 0).
bool held(const std::string& button);
void startLearning();                      // finds the connected wheels and gamepads, forgets what is held now
std::string learn();                       // the button pressed since then, or empty; call it often
std::string name(const std::string& button);
}
