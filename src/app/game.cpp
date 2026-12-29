#include "game.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <atomic>
#include <stdexcept>
#include <thread>

namespace pitwall::game {

bool isGameFolder(const fs::path& p) {
    std::error_code ec;
    return !p.empty() && fs::is_regular_file(p / "bin" / "win_x64" / "eurotrucks2.exe", ec);
}

static fs::path registryPath(HKEY root, const wchar_t* key, const wchar_t* value) {
    wchar_t buf[1024];
    DWORD size = sizeof buf;
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return {};
    return buf;
}

fs::path locate() {
    std::vector<fs::path> libraries;
    for (const fs::path& steam : {registryPath(HKEY_CURRENT_USER, L"SOFTWARE\\Valve\\Steam", L"SteamPath"),
                                  registryPath(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath")}) {
        if (steam.empty()) continue;
        libraries.push_back(steam);
        // Lines look like:  "path"  "D:\\SteamLibrary"
        const std::string vdf = readFile(steam / "steamapps" / "libraryfolders.vdf").value_or("");
        for (size_t p = vdf.find("\"path\""); p != std::string::npos; p = vdf.find("\"path\"", p + 6)) {
            const size_t a = vdf.find('"', p + 6), b = a == std::string::npos ? a : vdf.find('"', a + 1);
            if (b == std::string::npos) break;
            std::string s;
            for (size_t i = a + 1; i < b; ++i) { if (vdf[i] == '\\' && i + 1 < b) ++i; s += vdf[i]; }
            libraries.push_back(pathFromUtf8(s));
        }
    }
    for (const fs::path& l : libraries) {
        const fs::path game = l / "steamapps" / "common" / "Euro Truck Simulator 2";
        if (isGameFolder(game)) return fs::path(game).make_preferred();
    }
    return {};
}

fs::path documents() {
    PWSTR raw = nullptr;
    fs::path p;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &raw))) p = fs::path(raw) / "Euro Truck Simulator 2";
    CoTaskMemFree(raw);
    return p;
}

static HWND window() { return FindWindowW(L"prism3d", L"Euro Truck Simulator 2"); }
bool isRunning() { return window() != nullptr; }

static fs::path pluginFile(const fs::path& dir) { return dir / "bin" / "win_x64" / "plugins" / "ets2-pitwall.dll"; }

PluginState pluginState(const fs::path& dir, const std::string& dll) {
    if (!isGameFolder(dir)) return PluginState::NoGame;
    const auto installed = readFile(pluginFile(dir));
    if (!installed) return PluginState::Missing;
    return *installed == dll ? PluginState::Installed : PluginState::Outdated;
}

void installPlugin(const fs::path& dir, const std::string& dll) {
    if (!isGameFolder(dir)) throw std::runtime_error("Сначала укажите папку игры");
    if (!writeFileAtomic(pluginFile(dir), dll))
        throw std::runtime_error(isRunning() ? "Закройте игру: пока она запущена, плагин заменить нельзя"
                                             : "Нет доступа к папке игры. Запустите PitWall от имени администратора");
}

void removePlugin(const fs::path& dir) {
    std::error_code ec;
    fs::remove(pluginFile(dir), ec);
    if (ec) throw std::runtime_error("Не удалось удалить плагин. Закройте игру и повторите");
}

static void key(WORD scan, bool unicode = false) {
    INPUT in[2] = {};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wScan = in[1].ki.wScan = scan;
    in[0].ki.dwFlags = unicode ? KEYEVENTF_UNICODE : KEYEVENTF_SCANCODE;
    in[1].ki.dwFlags = in[0].ki.dwFlags | KEYEVENTF_KEYUP;
    SendInput(1, &in[0], sizeof(INPUT));
    Sleep(unicode ? 4 : 40);                    // the game polls keys once per frame
    SendInput(1, &in[1], sizeof(INPUT));
}

void sendConsole(const std::vector<std::string>& commands) {
    const HWND hwnd = window();
    if (!hwnd) throw std::runtime_error("Игра не запущена");
    static std::atomic<bool> busy{false};
    if (busy.exchange(true)) throw std::runtime_error("Предыдущая команда ещё выполняется");
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
    std::thread([hwnd, commands] {
        constexpr WORD kGrave = 0x29, kEnter = 0x1C;
        Sleep(250);
        // Never type into a foreign window if the focus did not switch.
        if (GetForegroundWindow() == hwnd) {
            key(kGrave); Sleep(200);
            for (const std::string& c : commands) {
                for (char ch : c) { if (GetForegroundWindow() != hwnd) break; key(static_cast<WORD>(static_cast<unsigned char>(ch)), true); }
                if (GetForegroundWindow() != hwnd) break;
                key(kEnter); Sleep(60);
            }
            if (GetForegroundWindow() == hwnd) key(kGrave);
        }
        busy = false;
    }).detach();
}
}
