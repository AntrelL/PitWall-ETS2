#include "input.h"
#include <windows.h>
#include <mmsystem.h>
#include <cstdio>
#include <set>
#include <vector>

namespace pitwall::input {
static std::vector<UINT> g_devices;
static std::set<std::string> g_before;

static DWORD joyButtons(UINT device) {
    JOYINFOEX info{};
    info.dwSize = sizeof info;
    info.dwFlags = JOY_RETURNBUTTONS;
    return joyGetPosEx(device, &info) == JOYERR_NOERROR ? info.dwButtons : 0;
}

bool held(const std::string& button) {
    unsigned a = 0, b = 0;
    if (std::sscanf(button.c_str(), "key:%u", &a) == 1) return a > 0 && a < 256 && (GetAsyncKeyState(int(a)) & 0x8000);
    if (std::sscanf(button.c_str(), "joy:%u:%u", &a, &b) == 2) return a < 16 && b < 32 && (joyButtons(a) >> b & 1);
    return false;
}

static std::set<std::string> pressed() {
    std::set<std::string> now;
    // Without the left and right mouse buttons, and without the general Shift, Ctrl and Alt: their sides have codes of their own.
    for (int k = 3; k < 255; ++k) if (k != VK_SHIFT && k != VK_CONTROL && k != VK_MENU && (GetAsyncKeyState(k) & 0x8000)) now.insert("key:" + std::to_string(k));
    for (const UINT d : g_devices) for (UINT b = 0, on = joyButtons(d); b < 32; ++b) if (on >> b & 1) now.insert("joy:" + std::to_string(d) + ":" + std::to_string(b));
    return now;
}

void startLearning() {
    g_devices.clear();
    // Asking for a missing device is slow, so it is done only here.
    for (UINT d = 0; d < 16; ++d) { JOYINFOEX i{}; i.dwSize = sizeof i; i.dwFlags = JOY_RETURNBUTTONS; if (joyGetPosEx(d, &i) == JOYERR_NOERROR) g_devices.push_back(d); }
    g_before = pressed();
}

std::string learn() {
    const auto now = pressed();
    for (const std::string& b : now) if (!g_before.contains(b)) return b;
    g_before = now;                        // a released button may be chosen by pressing it again
    return "";
}

std::string name(const std::string& button) {
    unsigned a = 0, b = 0;
    if (std::sscanf(button.c_str(), "joy:%u:%u", &a, &b) == 2) return "Joystick " + std::to_string(a + 1) + ", " + std::to_string(b + 1);
    if (std::sscanf(button.c_str(), "key:%u", &a) != 1) return "";
    if (a >= 4 && a <= 6) return "Mouse " + std::to_string(a - 1);
    UINT scan = MapVirtualKeyW(a, MAPVK_VK_TO_VSC_EX);
    if ((a >= VK_PRIOR && a <= VK_DOWN) || a == VK_INSERT || a == VK_DELETE || a == VK_DIVIDE || a == VK_NUMLOCK) scan |= 0x100;
    wchar_t text[64];
    const int n = GetKeyNameTextW(LONG((scan & 0xff) << 16 | (scan & 0xff00 ? 1u << 24 : 0)), text, 64);
    if (n <= 0) return "Key " + std::to_string(a);
    char out[200];
    return std::string(out, size_t(WideCharToMultiByte(CP_UTF8, 0, text, n, out, sizeof out, nullptr, nullptr)));
}
}
