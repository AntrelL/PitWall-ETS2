#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <wrl.h>
#include <shobjidl.h>
#include <commdlg.h>
#include <string>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include "WebView2.h"
#include "telemetry_data.h"

using namespace Microsoft::WRL;

extern const uint8_t  PLUGIN_DLL[];
extern const uint32_t PLUGIN_DLL_SIZE;

#define PITWALL_VERSION L"0.2.0"
#define TIMER_TELEMETRY 1001u

// ───────────── Globals ───────────────────────────────────────────────────────

static HWND                            g_hwnd;
static ComPtr<ICoreWebView2Controller> g_controller;
static ComPtr<ICoreWebView2>           g_webview;
static bool                            g_firstLaunch = false;

struct Config { std::wstring ets2Path; };
static Config g_config;

// Telemetry shared memory (read-only from this process)
static HANDLE             g_tel_shm   = nullptr;
static const TelemetryData* g_tel_ptr = nullptr;
static uint32_t           g_tel_last_counter = 0;
static bool               g_tel_was_active   = false;

// ───────────── String helpers ────────────────────────────────────────────────

static std::wstring GetExeDir() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring p(buf);
    auto pos = p.rfind(L'\\');
    return pos != std::wstring::npos ? p.substr(0, pos + 1) : L"";
}

static std::string WToUtf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

static std::wstring Utf8ToW(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring ws(n - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, ws.data(), n);
    return ws;
}

static std::wstring JsonEscape(const std::wstring& s) {
    std::wstring r;
    for (wchar_t c : s) {
        switch (c) {
        case L'\\': r += L"\\\\"; break;
        case L'"':  r += L"\\\""; break;
        case L'\n': r += L"\\n";  break;
        case L'\r': r += L"\\r";  break;
        default:    r += c;
        }
    }
    return r;
}

static std::wstring JsonGet(const std::wstring& json, const wchar_t* key) {
    std::wstring k = std::wstring(L"\"") + key + L"\"";
    auto p = json.find(k);
    if (p == std::wstring::npos) return {};
    p = json.find(L':', p + k.size());
    if (p == std::wstring::npos) return {};
    p = json.find(L'"', p);
    if (p == std::wstring::npos) return {};
    ++p;
    std::wstring val;
    while (p < json.size() && json[p] != L'"') {
        if (json[p] == L'\\' && p + 1 < json.size()) {
            switch (json[++p]) {
            case L'\\': val += L'\\'; break;
            case L'"':  val += L'"';  break;
            case L'n':  val += L'\n'; break;
            default:    val += json[p];
            }
        } else {
            val += json[p];
        }
        ++p;
    }
    return val;
}

// ───────────── Config ────────────────────────────────────────────────────────

static std::wstring ConfigPath()   { return GetExeDir() + L"pitwall-ets2.config"; }
static bool         ConfigExists() { return GetFileAttributesW(ConfigPath().c_str()) != INVALID_FILE_ATTRIBUTES; }

static Config LoadConfig() {
    Config cfg;
    HANDLE hf = CreateFileW(ConfigPath().c_str(), GENERIC_READ, FILE_SHARE_READ,
                            nullptr, OPEN_EXISTING, 0, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return cfg;
    DWORD sz = GetFileSize(hf, nullptr);
    if (sz && sz != INVALID_FILE_SIZE) {
        std::string buf(sz, '\0');
        DWORD rd = 0;
        ReadFile(hf, buf.data(), sz, &rd, nullptr);
        cfg.ets2Path = JsonGet(Utf8ToW(buf), L"ets2_path");
    }
    CloseHandle(hf);
    return cfg;
}

static void SaveConfig(const Config& cfg) {
    std::string json = "{\n  \"ets2_path\": \""
                     + WToUtf8(JsonEscape(cfg.ets2Path))
                     + "\"\n}\n";
    HANDLE hf = CreateFileW(ConfigPath().c_str(), GENERIC_WRITE, 0,
                            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return;
    DWORD wr = 0;
    WriteFile(hf, json.c_str(), (DWORD)json.size(), &wr, nullptr);
    CloseHandle(hf);
}

// ───────────── ETS2 detection ────────────────────────────────────────────────

static bool IsValidETS2Path(const std::wstring& path) {
    if (path.empty()) return false;
    return GetFileAttributesW((path + L"\\bin\\win_x64\\eurotrucks2.exe").c_str())
           != INVALID_FILE_ATTRIBUTES;
}

static std::wstring DetectETS2() {
    auto checkReg = [](HKEY root, const wchar_t* sub) -> std::wstring {
        HKEY hk;
        if (RegOpenKeyExW(root, sub, 0, KEY_READ, &hk) != ERROR_SUCCESS) return {};
        wchar_t val[512] = {};
        DWORD sz = sizeof(val);
        bool ok = RegQueryValueExW(hk, L"InstallPath", nullptr, nullptr, (LPBYTE)val, &sz) == ERROR_SUCCESS;
        RegCloseKey(hk);
        if (!ok) return {};
        std::wstring p = std::wstring(val) + L"\\steamapps\\common\\Euro Truck Simulator 2";
        return IsValidETS2Path(p) ? p : L"";
    };
    std::wstring r;
    r = checkReg(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam");
    if (!r.empty()) return r;
    r = checkReg(HKEY_CURRENT_USER, L"SOFTWARE\\Valve\\Steam");
    if (!r.empty()) return r;
    std::wstring exeDir = GetExeDir();
    if (!exeDir.empty() && exeDir.back() == L'\\') exeDir.pop_back();
    auto pos = exeDir.rfind(L'\\');
    if (pos != std::wstring::npos) {
        std::wstring candidate = exeDir.substr(0, pos) + L"\\Euro Truck Simulator 2";
        if (IsValidETS2Path(candidate)) return candidate;
    }
    for (auto p : {
        L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Euro Truck Simulator 2",
        L"C:\\Program Files\\Steam\\steamapps\\common\\Euro Truck Simulator 2",
        L"D:\\SteamLibrary\\steamapps\\common\\Euro Truck Simulator 2",
        L"E:\\SteamLibrary\\steamapps\\common\\Euro Truck Simulator 2",
    }) { if (IsValidETS2Path(p)) return p; }
    return {};
}

// ───────────── Dialogs ───────────────────────────────────────────────────────

static std::wstring BrowseForFolder() {
    IFileOpenDialog* pfd = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) return {};
    DWORD opts = 0;
    pfd->GetOptions(&opts);
    pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    pfd->SetTitle(L"Select Euro Truck Simulator 2 folder");
    std::wstring result;
    if (SUCCEEDED(pfd->Show(g_hwnd))) {
        IShellItem* psi = nullptr;
        if (SUCCEEDED(pfd->GetResult(&psi))) {
            wchar_t* path = nullptr;
            if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                result = path;
                CoTaskMemFree(path);
            }
            psi->Release();
        }
    }
    pfd->Release();
    return result;
}

// ───────────── Extract / Install ────────────────────────────────────────────

static void PostJS(const std::wstring& json) {
    if (g_webview) g_webview->PostWebMessageAsJson(json.c_str());
}

static void ExtractPluginDll() {
    wchar_t path[MAX_PATH] = L"ets2-pitwall.dll";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize  = sizeof(ofn);
    ofn.hwndOwner    = g_hwnd;
    ofn.lpstrFilter  = L"DLL Files\0*.dll\0All Files\0*.*\0";
    ofn.lpstrFile    = path;
    ofn.nMaxFile     = MAX_PATH;
    ofn.lpstrTitle   = L"Save Plugin DLL";
    ofn.lpstrDefExt  = L"dll";
    ofn.Flags        = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;
    HANDLE hf = CreateFileW(path, GENERIC_WRITE, 0, nullptr,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        MessageBoxW(g_hwnd, L"Failed to create file.", L"PitWall ETS2", MB_ICONERROR);
        return;
    }
    DWORD written = 0;
    WriteFile(hf, PLUGIN_DLL, PLUGIN_DLL_SIZE, &written, nullptr);
    CloseHandle(hf);
    std::wstring name(path);
    auto slash = name.rfind(L'\\');
    if (slash != std::wstring::npos) name = name.substr(slash + 1);
    PostJS(L"{\"type\":\"extractDone\",\"name\":\"" + JsonEscape(name) + L"\"}");
}

static void InstallPlugin() {
    if (!IsValidETS2Path(g_config.ets2Path)) {
        PostJS(L"{\"type\":\"installResult\",\"ok\":false,"
               L"\"msg\":\"Configure a valid ETS2 path first.\"}");
        return;
    }
    std::wstring pluginsDir = g_config.ets2Path + L"\\bin\\win_x64\\plugins";
    CreateDirectoryW(pluginsDir.c_str(), nullptr);
    std::wstring dllPath = pluginsDir + L"\\ets2-pitwall.dll";
    HANDLE hf = CreateFileW(dllPath.c_str(), GENERIC_WRITE, 0, nullptr,
                            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        wchar_t msg[256];
        swprintf_s(msg, L"Write failed (error %lu). Try running as administrator.", err);
        PostJS(std::wstring(L"{\"type\":\"installResult\",\"ok\":false,\"msg\":\"")
               + JsonEscape(msg) + L"\"}");
        return;
    }
    DWORD written = 0;
    WriteFile(hf, PLUGIN_DLL, PLUGIN_DLL_SIZE, &written, nullptr);
    CloseHandle(hf);
    PostJS(L"{\"type\":\"installResult\",\"ok\":true,"
           L"\"msg\":\"Plugin installed. Restart ETS2 to activate.\"}");
}

// ───────────── Telemetry bridge ──────────────────────────────────────────────

static bool TelemetryOpen() {
    if (g_tel_shm) return true;
    g_tel_shm = OpenFileMappingA(FILE_MAP_READ, FALSE, PITWALL_SHM_NAME);
    if (!g_tel_shm) return false;
    g_tel_ptr = static_cast<const TelemetryData*>(
        MapViewOfFile(g_tel_shm, FILE_MAP_READ, 0, 0, sizeof(TelemetryData)));
    if (!g_tel_ptr) {
        CloseHandle(g_tel_shm);
        g_tel_shm = nullptr;
        return false;
    }
    return true;
}

static void TelemetryClose() {
    if (g_tel_ptr)  { UnmapViewOfFile(const_cast<TelemetryData*>(g_tel_ptr)); g_tel_ptr = nullptr; }
    if (g_tel_shm)  { CloseHandle(g_tel_shm); g_tel_shm = nullptr; }
    g_tel_last_counter = 0;
}

static std::wstring BuildTelemetryJson(const TelemetryData& d) {
    std::string j;
    j.reserve(2048);
    j = "{\"type\":\"telemetry\"";

    auto f = [&](const char* k, float v, int p = 1) {
        char buf[48]; snprintf(buf, sizeof(buf), "%.*f", p, static_cast<double>(v));
        j += ",\""; j += k; j += "\":"; j += buf;
    };
    auto iv = [&](const char* k, int32_t v) {
        char buf[24]; snprintf(buf, sizeof(buf), "%d", v);
        j += ",\""; j += k; j += "\":"; j += buf;
    };
    auto uv = [&](const char* k, uint32_t v) {
        char buf[24]; snprintf(buf, sizeof(buf), "%u", v);
        j += ",\""; j += k; j += "\":"; j += buf;
    };
    auto b = [&](const char* k, uint8_t v) {
        j += ",\""; j += k; j += "\":"; j += (v ? "true" : "false");
    };
    auto sv = [&](const char* k, const char* v) {
        j += ",\""; j += k; j += "\":\""; j += v; j += "\"";
    };

    b("sdk_active", d.sdk_active);
    b("paused",     d.paused);
    f("speed_kmh",  d.speed * 3.6f);
    f("rpm",        d.rpm, 0);
    f("rpm_max",    d.rpm_max, 0);
    iv("gear",      d.gear);
    iv("gear_dash", d.gear_dash);
    f("steer",      d.steer, 3);
    f("throttle",   d.throttle, 3);
    f("brake",      d.brake, 3);
    f("clutch",     d.clutch, 3);
    f("spd_limit_kmh", d.spd_limit * 3.6f);
    b("cruise_on",  d.cruise_on);
    f("cruise_kmh", d.cruise_spd * 3.6f);
    f("route_km",   d.route_dist / 1000.f, 2);
    f("odometer",   d.odometer, 1);
    f("fuel",       d.fuel, 1);
    f("fuel_cap",   d.fuel_cap, 0);
    f("fuel_range", d.fuel_range, 1);
    f("fuel_avg",   d.fuel_avg, 3);
    f("oil_pres",   d.oil_pres, 2);
    f("oil_temp",   d.oil_temp, 1);
    f("water_temp", d.water_temp, 1);
    f("brake_temp", d.brake_temp, 1);
    f("air_pres",   d.air_pres, 1);
    f("battery",    d.battery, 2);
    f("wear_engine",  d.wear_engine, 4);
    f("wear_trans",   d.wear_trans, 4);
    f("wear_cabin",   d.wear_cabin, 4);
    f("wear_chassis", d.wear_chassis, 4);
    f("wear_wheels",  d.wear_wheels, 4);
    b("engine_on",  d.engine_on);
    b("electric_on",d.electric_on);
    b("park_brake", d.park_brake);
    b("motor_brake",d.motor_brake);
    b("wipers",     d.wipers);
    b("blink_l",    d.blink_l);
    b("blink_r",    d.blink_r);
    b("hazard",     d.hazard);
    b("lt_park",    d.lt_park);
    b("lt_low",     d.lt_low);
    b("lt_high",    d.lt_high);
    b("lt_beacon",  d.lt_beacon);
    b("lt_brake",   d.lt_brake);
    b("lt_reverse", d.lt_reverse);
    b("diff_lock",  d.diff_lock);
    b("lift_axle",  d.lift_axle);
    b("fuel_warn",  d.fuel_warn);
    b("oil_warn",   d.oil_warn);
    b("water_warn", d.water_warn);
    b("air_warn",   d.air_warn);
    b("air_emerg",  d.air_emerg);
    b("bat_warn",   d.bat_warn);
    b("adblue_warn",d.adblue_warn);
    iv("retarder",  d.retarder);
    uv("planned_km",d.planned_km);
    sv("cargo",     d.cargo);
    sv("source_city", d.source_city);
    sv("dest_city",   d.dest_city);
    f("cargo_mass", d.cargo_mass, 0);

    // Wheels
    j += ",\"wheels\":[";
    bool fw = true;
    for (uint32_t wi = 0; wi < PITWALL_MAX_WHEELS; ++wi) {
        const WheelData& w = d.wheels[wi];
        if (w.radius < 0.05f) continue;
        if (!fw) j += ',';
        fw = false;
        float spd   = fabsf(d.speed);
        float lin   = fabsf(w.angular_vel) * w.radius; // m/s surface speed
        float denom = spd > 0.5f ? spd : 0.5f;
        float slip  = (lin - spd) / denom * 100.f;
        slip = slip < -100.f ? -100.f : (slip > 100.f ? 100.f : slip);
        char wb[192];
        snprintf(wb, sizeof(wb),
            "{\"idx\":%u,\"on_ground\":%s,\"powered\":%s,"
            "\"slip_pct\":%.1f,\"susp_mm\":%.1f,\"radius\":%.3f}",
            wi,
            w.on_ground ? "true" : "false",
            w.powered   ? "true" : "false",
            static_cast<double>(slip),
            static_cast<double>(w.susp_defl * 1000.f),
            static_cast<double>(w.radius));
        j += wb;
    }
    j += "]}";
    return Utf8ToW(j);
}

static void TelemetryPoll() {
    if (!TelemetryOpen()) {
        if (g_tel_was_active) {
            g_tel_was_active = false;
            PostJS(L"{\"type\":\"telemetry\",\"sdk_active\":false,\"paused\":false}");
        }
        return;
    }
    TelemetryData local;
    memcpy(&local, g_tel_ptr, sizeof(TelemetryData));

    if (local.version != PITWALL_SHM_VERSION) {
        TelemetryClose();
        return;
    }
    // Stale check: if no write for 3s, treat as disconnected
    if (GetTickCount64() > local.timestamp_ms + 3000ULL) {
        if (g_tel_was_active) {
            g_tel_was_active = false;
            PostJS(L"{\"type\":\"telemetry\",\"sdk_active\":false,\"paused\":false}");
        }
        return;
    }
    if (local.write_counter == g_tel_last_counter) return; // no new frame
    g_tel_last_counter = local.write_counter;
    g_tel_was_active = true;

    PostJS(BuildTelemetryJson(local));
}

// ───────────── WebView2 messaging ────────────────────────────────────────────

static void SendInit() {
    PostJS(L"{\"type\":\"init\","
           L"\"version\":\"" PITWALL_VERSION L"\","
           L"\"firstLaunch\":" + std::wstring(g_firstLaunch ? L"true" : L"false") +
           L",\"config\":{\"ets2Path\":\"" + JsonEscape(g_config.ets2Path) + L"\"}}");
}

static void OnWebMessage(const std::wstring& msg) {
    std::wstring type = JsonGet(msg, L"type");

    if (type == L"browseFolder") {
        std::wstring path = BrowseForFolder();
        if (!path.empty())
            PostJS(L"{\"type\":\"folderSelected\",\"path\":\"" + JsonEscape(path) + L"\"}");

    } else if (type == L"detectETS2") {
        std::wstring path = DetectETS2();
        PostJS(L"{\"type\":\"detected\",\"path\":\"" + JsonEscape(path) + L"\"}");

    } else if (type == L"validatePath") {
        bool valid = IsValidETS2Path(JsonGet(msg, L"path"));
        PostJS(valid ? L"{\"type\":\"pathValidated\",\"valid\":true}"
                     : L"{\"type\":\"pathValidated\",\"valid\":false}");

    } else if (type == L"saveSettings") {
        g_config.ets2Path = JsonGet(msg, L"ets2Path");
        SaveConfig(g_config);
        g_firstLaunch = false;
        PostJS(L"{\"type\":\"settingsSaved\"}");

    } else if (type == L"extractResource") {
        if (JsonGet(msg, L"id") == L"plugin_dll") ExtractPluginDll();

    } else if (type == L"installPlugin") {
        InstallPlugin();
    }
}

// ───────────── UI ────────────────────────────────────────────────────────────

static const std::wstring UI_HTML = std::wstring(LR"PW1(
<!DOCTYPE html><html><head><meta charset="utf-8">
<style>
*,*::before,*::after{box-sizing:border-box;margin:0;padding:0}
:root{
  --bg:#0a0a0c;--surface:#111116;--surface2:#17171e;--border:#21212c;
  --accent:#3b82f6;--accent-h:#2563eb;--text:#e2e4e9;--muted:#5a5f6e;
  --success:#22c55e;--error:#ef4444;--warn:#f59e0b;
}
body{background:var(--bg);color:var(--text);font-family:'Segoe UI',system-ui,sans-serif;
  font-size:14px;height:100vh;overflow:hidden;-webkit-user-select:none;user-select:none;}
/* ── Main (waiting) screen ── */
.main{display:flex;flex-direction:column;align-items:center;justify-content:center;
  height:100vh;gap:10px;}
.logo{font-size:56px;font-weight:700;letter-spacing:-2px;color:#fff;line-height:1;}
.logo span{color:var(--accent);}
.subtitle{font-size:11px;letter-spacing:5px;text-transform:uppercase;color:var(--muted);}
.version{font-size:13px;color:#2e3040;margin-top:6px;}
.conn-status{display:flex;align-items:center;gap:8px;margin-top:18px;
  font-size:12px;color:var(--muted);letter-spacing:1px;}
.conn-dot{width:8px;height:8px;border-radius:50%;background:var(--muted);}
.conn-dot.live{background:var(--success);}
.conn-dot.paused{background:var(--warn);}
/* ── Toolbar ── */
.toolbar{position:fixed;top:14px;right:14px;display:flex;gap:6px;}
.icon-btn{width:34px;height:34px;background:var(--surface);border:1px solid var(--border);
  border-radius:8px;cursor:pointer;display:flex;align-items:center;justify-content:center;
  color:var(--muted);transition:color .15s,border-color .15s,background .15s;}
.icon-btn:hover{color:var(--text);border-color:#3b4060;background:var(--surface2);}
.icon-btn svg{width:16px;height:16px;}
/* ── Overlay / Panel ── */
.overlay{position:fixed;inset:0;background:rgba(0,0,0,.7);backdrop-filter:blur(6px);
  display:flex;align-items:center;justify-content:center;opacity:0;pointer-events:none;
  transition:opacity .2s;z-index:100;}
.overlay.open{opacity:1;pointer-events:all;}
.panel{background:var(--surface);border:1px solid var(--border);border-radius:14px;
  width:500px;max-width:92vw;transform:translateY(10px) scale(.98);transition:transform .2s;
  overflow:hidden;box-shadow:0 24px 64px rgba(0,0,0,.6);}
.overlay.open .panel{transform:translateY(0) scale(1);}
.panel-header{display:flex;align-items:center;justify-content:space-between;
  padding:18px 20px 14px;border-bottom:1px solid var(--border);}
.panel-header h2{font-size:15px;font-weight:600;}
.close-btn{width:26px;height:26px;background:transparent;border:none;border-radius:6px;
  color:var(--muted);cursor:pointer;font-size:14px;display:flex;align-items:center;
  justify-content:center;transition:color .15s,background .15s;line-height:1;}
.close-btn:hover{color:var(--text);background:var(--surface2);}
.panel-body{padding:20px;display:flex;flex-direction:column;gap:16px;}
.panel-footer{display:flex;justify-content:flex-end;gap:8px;padding:14px 20px 18px;
  border-top:1px solid var(--border);}
.welcome{background:rgba(59,130,246,.08);border:1px solid rgba(59,130,246,.2);
  border-radius:8px;padding:11px 14px;color:#93c5fd;font-size:13px;line-height:1.55;display:none;}
.field{display:flex;flex-direction:column;gap:7px;}
.field>label{font-size:11px;font-weight:600;color:var(--muted);text-transform:uppercase;letter-spacing:.6px;}
.input-row{display:flex;gap:6px;}
input[type=text]{flex:1;background:var(--bg);border:1px solid var(--border);border-radius:7px;
  color:var(--text);padding:8px 11px;font-size:12.5px;font-family:'Cascadia Code','Consolas',monospace;
  outline:none;min-width:0;transition:border-color .15s;-webkit-user-select:text;user-select:text;}
input[type=text]:focus{border-color:#3b4060;}
input[type=text].valid{border-color:var(--success);}
input[type=text].invalid{border-color:var(--error);}
.btn{padding:8px 14px;border-radius:7px;border:1px solid var(--border);
  background:var(--surface2);color:var(--text);font-size:13px;cursor:pointer;
  white-space:nowrap;transition:border-color .15s,background .15s;line-height:1;}
.btn:hover{border-color:#3b4060;background:#1e1e28;}
.btn.primary{background:var(--accent);border-color:var(--accent);font-weight:500;}
.btn.primary:hover{background:var(--accent-h);border-color:var(--accent-h);}
.btn.success-btn{background:#15803d;border-color:#15803d;}
.btn.success-btn:hover{background:#166534;border-color:#166534;}
.field-actions{display:flex;gap:10px;align-items:center;}
.field-actions .status-row{flex:1;min-width:0;}
.status-row{font-size:12px;min-height:16px;display:flex;align-items:center;gap:5px;color:var(--muted);}
.status-row.ok{color:var(--success);}
.status-row.err{color:var(--error);}
.section-divider{height:1px;background:var(--border);margin:4px 0;}
.section-label{font-size:11px;font-weight:600;color:var(--muted);text-transform:uppercase;letter-spacing:.6px;}
.section-desc{font-size:13px;color:var(--muted);line-height:1.5;}
.resource-list{display:flex;flex-direction:column;gap:8px;}
.resource-item{display:flex;align-items:center;justify-content:space-between;gap:14px;
  padding:12px 14px;background:var(--bg);border:1px solid var(--border);border-radius:8px;}
.resource-info{display:flex;flex-direction:column;gap:4px;min-width:0;}
.resource-name{font-size:13px;font-weight:500;font-family:'Cascadia Code','Consolas',monospace;}
.resource-desc{font-size:12px;color:var(--muted);line-height:1.4;}
.resource-desc code{font-family:'Cascadia Code','Consolas',monospace;font-size:11px;
  background:rgba(255,255,255,.06);padding:1px 5px;border-radius:3px;}
/* ── Dashboard ── */
.dashboard{display:none;flex-direction:column;height:100vh;gap:0;padding:0;}
.db-status{display:flex;align-items:center;justify-content:space-between;padding:6px 14px;
  background:var(--surface);border-bottom:1px solid var(--border);flex-shrink:0;height:34px;}
.db-logo{font-size:13px;font-weight:700;letter-spacing:-0.5px;color:#fff;}
.db-logo span{color:var(--accent);}
.db-ver{font-size:11px;color:#2e3040;margin-left:6px;}
.db-live{display:flex;align-items:center;gap:5px;font-size:11px;letter-spacing:1px;text-transform:uppercase;}
.db-dot{width:7px;height:7px;border-radius:50%;background:var(--muted);}
.db-dot.live{background:var(--success);}
.db-dot.paused{background:var(--warn);animation:blink 1s step-end infinite;}
@keyframes blink{50%{opacity:0;}}
.db-content{display:grid;grid-template-rows:1fr 1fr auto auto;flex:1;min-height:0;}
.db-row1{display:grid;grid-template-columns:180px 1fr 120px 160px;border-bottom:1px solid var(--border);}
.db-row2{display:grid;grid-template-columns:1fr 1fr 1fr;border-bottom:1px solid var(--border);}
.db-row3{display:grid;grid-template-columns:1fr 1fr;border-bottom:1px solid var(--border);}
.db-row4{padding:8px 14px;display:flex;align-items:center;gap:20px;}
.db-card{padding:10px 14px;border-right:1px solid var(--border);display:flex;flex-direction:column;gap:6px;overflow:hidden;}
.db-card:last-child{border-right:none;}
.card-lbl{font-size:9px;font-weight:700;letter-spacing:2px;text-transform:uppercase;color:var(--muted);}
/* ── Speed card ── */
.spd-val{font-size:56px;font-weight:700;line-height:1;color:#fff;
  font-family:'Cascadia Code','Consolas',monospace;letter-spacing:-2px;}
.spd-unit{font-size:11px;color:var(--muted);letter-spacing:2px;text-transform:uppercase;}
.spd-limit{display:flex;align-items:center;gap:6px;margin-top:4px;}
.limit-box{background:#ef4444;color:#fff;font-size:11px;font-weight:700;
  padding:2px 6px;border-radius:4px;font-family:'Cascadia Code','Consolas',monospace;}
/* ── RPM card ── */
.rpm-bar-track{height:12px;background:var(--surface2);border-radius:3px;overflow:hidden;position:relative;}
.rpm-bar-fill{height:100%;width:0%;border-radius:3px;transition:width .05s;
  background:linear-gradient(90deg,#22c55e 0%,#f59e0b 75%,#ef4444 90%);}
.rpm-nums{display:flex;justify-content:space-between;align-items:baseline;margin-top:4px;}
.rpm-cur{font-size:28px;font-weight:700;font-family:'Cascadia Code','Consolas',monospace;line-height:1;}
.rpm-max-lbl{font-size:10px;color:var(--muted);}
/* ── Gear card ── */
.gear-disp{font-size:64px;font-weight:900;text-align:center;line-height:1;
  font-family:'Cascadia Code','Consolas',monospace;color:var(--accent);}
.gear-disp.reverse{color:var(--error);}
.gear-disp.neutral{color:var(--muted);}
/* ── Input bars ── */
.inp-row{display:flex;align-items:center;gap:8px;}
.inp-lbl{font-size:9px;font-weight:700;letter-spacing:1px;color:var(--muted);width:14px;text-align:right;}
.bar-track{flex:1;height:10px;background:var(--surface2);border-radius:3px;overflow:hidden;}
.bar-fill{height:100%;width:0%;border-radius:3px;transition:width .05s;}
.bar-th{background:#22c55e;}
.bar-br{background:#ef4444;}
.bar-cl{background:#f59e0b;}
.steer-track{position:relative;height:6px;background:var(--surface2);border-radius:3px;margin-top:4px;}
.steer-center{position:absolute;left:50%;top:0;width:1px;height:100%;background:var(--border);}
.steer-dot{position:absolute;top:-3px;left:50%;width:12px;height:12px;border-radius:50%;
  background:var(--accent);transform:translateX(-50%);transition:left .05s;}
/* ── Fuel card ── */
.fuel-nums{font-family:'Cascadia Code','Consolas',monospace;font-size:15px;}
.fuel-nums .big{font-size:24px;font-weight:700;}
.fuel-detail{font-size:11px;color:var(--muted);}
.bar-fuel{background:linear-gradient(90deg,#ef4444 0%,#f59e0b 30%,#22c55e 60%);}
/* ── Engine card ── */
.eng-row{display:flex;justify-content:space-between;align-items:center;font-size:12px;}
.eng-row .val{font-family:'Cascadia Code','Consolas',monospace;font-size:14px;}
.eng-row .warn{color:var(--error);}
/* ── Nav card ── */
.nav-big{font-size:22px;font-weight:700;font-family:'Cascadia Code','Consolas',monospace;}
/* ── Lights strip ── */
.lights-strip{padding:8px 14px;border-right:1px solid var(--border);}
.lt-row{display:flex;flex-wrap:wrap;gap:5px;margin-top:4px;}
.lt{padding:2px 6px;border-radius:4px;font-size:10px;font-weight:700;letter-spacing:.5px;
  background:var(--surface2);border:1px solid var(--border);color:var(--muted);transition:all .1s;}
.lt.on{background:rgba(251,191,36,.15);border-color:var(--warn);color:var(--warn);}
.lt.lt-green.on{background:rgba(34,197,94,.15);border-color:var(--success);color:var(--success);}
.lt.lt-red.on{background:rgba(239,68,68,.15);border-color:var(--error);color:var(--error);}
.lt.lt-blue.on{background:rgba(59,130,246,.15);border-color:var(--accent);color:var(--accent);}
/* ── Warn strip ── */
.warn-strip{padding:8px 14px;}
.warn-row{display:flex;gap:5px;margin-top:4px;flex-wrap:wrap;}
.warn-chip{padding:2px 7px;border-radius:4px;font-size:10px;font-weight:700;letter-spacing:.5px;
  background:var(--surface2);border:1px solid var(--border);color:var(--muted);transition:all .2s;}
.warn-chip.active{background:rgba(239,68,68,.2);border-color:var(--error);color:var(--error);
  animation:blink 0.8s step-end infinite;}
/* ── Wear strip ── */
.wear-items{display:flex;gap:14px;flex:1;}
.wear-item{display:flex;align-items:center;gap:6px;flex:1;}
.wear-lbl{font-size:9px;font-weight:700;letter-spacing:1px;color:var(--muted);width:32px;}
.wear-bar-track{flex:1;height:8px;background:var(--surface2);border-radius:3px;overflow:hidden;}
.bar-wear{background:linear-gradient(90deg,#22c55e 0%,#f59e0b 50%,#ef4444 80%);transition:width .3s;}
.wear-pct{font-size:10px;color:var(--muted);width:30px;text-align:right;}
</style>
)PW1" LR"PW2(</head><body>

<!-- ── Waiting / logo screen ── -->
<div class="main" id="main">
  <div class="logo">Pit<span>Wall</span> ETS2</div>
  <div class="subtitle">Engineering Control Panel</div>
  <div class="version" id="version">v0.2.0</div>
  <div class="conn-status">
    <div class="conn-dot" id="conn-dot"></div>
    <span id="conn-text">Waiting for ETS2...</span>
  </div>
</div>

<!-- ── Dashboard ── -->
<div class="dashboard" id="dashboard">
  <div class="db-status">
    <div style="display:flex;align-items:center;gap:2px">
      <span class="db-logo">Pit<span>Wall</span> ETS2</span>
      <span class="db-ver" id="db-ver">v0.2.0</span>
    </div>
    <div class="db-live">
      <div class="db-dot" id="db-dot"></div>
      <span id="db-status-txt">WAITING</span>
    </div>
    <div style="display:flex;gap:6px">
      <button class="icon-btn" onclick="openExtract()" title="Extract Resources">
        <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
          <path d="M21 15v4a2 2 0 01-2 2H5a2 2 0 01-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/>
        </svg>
      </button>
      <button class="icon-btn" onclick="openSettings(false)" title="Settings">
        <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
          <circle cx="12" cy="12" r="3"/>
          <path d="M12 1v2M12 21v2M4.22 4.22l1.42 1.42M18.36 18.36l1.42 1.42M1 12h2M21 12h2M4.22 19.78l1.42-1.42M18.36 5.64l1.42-1.42"/>
        </svg>
      </button>
    </div>
  </div>
  <div class="db-content">
    <!-- Row 1: Speed | RPM | Gear | Inputs -->
    <div class="db-row1">
      <div class="db-card">
        <div class="card-lbl">SPEED</div>
        <div class="spd-val" id="spd">0.0</div>
        <div class="spd-unit">km/h</div>
        <div class="spd-limit"><div class="limit-box" id="limit-box">80</div><span style="font-size:10px;color:var(--muted)">km/h limit</span></div>
      </div>
      <div class="db-card">
        <div class="card-lbl">RPM</div>
        <div class="rpm-bar-track"><div class="rpm-bar-fill" id="rpm-bar"></div></div>
        <div class="rpm-nums">
          <span class="rpm-cur" id="rpm-val">0</span>
          <span class="rpm-max-lbl">/ <span id="rpm-max">3500</span> rpm</span>
        </div>
        <div style="margin-top:auto">
          <div style="font-size:10px;color:var(--muted)">CRUISE</div>
          <div id="cruise-row" style="font-size:13px;font-family:'Cascadia Code','Consolas',monospace;color:var(--muted)">—</div>
        </div>
      </div>
      <div class="db-card" style="align-items:center;justify-content:center;">
        <div class="card-lbl">GEAR</div>
        <div class="gear-disp" id="gear-disp">N</div>
      </div>
      <div class="db-card">
        <div class="card-lbl">INPUTS</div>
        <div class="inp-row"><span class="inp-lbl">TH</span><div class="bar-track"><div class="bar-fill bar-th" id="th-bar"></div></div></div>
        <div class="inp-row"><span class="inp-lbl">BR</span><div class="bar-track"><div class="bar-fill bar-br" id="br-bar"></div></div></div>
        <div class="inp-row"><span class="inp-lbl">CL</span><div class="bar-track"><div class="bar-fill bar-cl" id="cl-bar"></div></div></div>
        <div style="margin-top:4px"><div class="card-lbl">STEER</div>
          <div class="steer-track"><div class="steer-center"></div><div class="steer-dot" id="steer-dot"></div></div>
        </div>
      </div>
    </div>
    <!-- Row 2: Fuel | Engine | Navigation -->
    <div class="db-row2">
      <div class="db-card">
        <div class="card-lbl">FUEL</div>
        <div class="fuel-nums"><span class="big" id="fuel-val">0</span><span style="color:var(--muted)"> / <span id="fuel-cap">0</span> L</span></div>
        <div class="bar-track" style="margin:4px 0"><div class="bar-fill bar-fuel" id="fuel-bar"></div></div>
        <div class="fuel-detail">RANGE <span id="fuel-range">—</span> km</div>
        <div class="fuel-detail">AVG <span id="fuel-avg">—</span> L/km</div>
      </div>
      <div class="db-card">
        <div class="card-lbl">ENGINE</div>
        <div class="eng-row"><span class="muted">OIL</span><span class="val" id="oil-temp">—</span><span style="font-size:10px;color:var(--muted)">°C / <span id="oil-pres">—</span>psi</span></div>
        <div class="eng-row"><span class="muted">H₂O</span><span class="val" id="water-temp">—</span><span style="font-size:10px;color:var(--muted)">°C</span></div>
        <div class="eng-row"><span class="muted">BRAKE</span><span class="val" id="brake-temp">—</span><span style="font-size:10px;color:var(--muted)">°C</span></div>
        <div class="eng-row"><span class="muted">AIR</span><span class="val" id="air-pres">—</span><span style="font-size:10px;color:var(--muted)">psi</span></div>
        <div class="eng-row"><span class="muted">BAT</span><span class="val" id="battery">—</span><span style="font-size:10px;color:var(--muted)">V</span></div>
      </div>
      <div class="db-card">
        <div class="card-lbl">NAVIGATION</div>
        <div style="font-size:10px;color:var(--muted)">REMAINING</div>
        <div class="nav-big" id="nav-dist">—</div>
        <div style="font-size:10px;color:var(--muted)">km</div>
        <div style="margin-top:6px;font-size:11px;color:var(--muted)" id="nav-route">—</div>
        <div style="margin-top:auto;font-size:10px;color:var(--muted)">ODOMETER <span id="odometer" style="font-family:'Cascadia Code','Consolas',monospace;color:var(--text)">—</span> km</div>
      </div>
    </div>
    <!-- Row 3: Lights | Warnings -->
    <div class="db-row3">
      <div class="lights-strip db-card">
        <div class="card-lbl">LIGHTS</div>
        <div class="lt-row">
          <div class="lt lt-green" id="lt-park">PARK</div>
          <div class="lt lt-green" id="lt-low">LOW</div>
          <div class="lt lt-blue" id="lt-high">HIGH</div>
          <div class="lt lt-green" id="lt-bcn">BCN</div>
          <div class="lt" id="lt-brake">BRK</div>
          <div class="lt" id="lt-rev">REV</div>
          <div class="lt" id="lt-bl">◄</div>
          <div class="lt" id="lt-br">►</div>
          <div class="lt" id="lt-haz">HAZ</div>
          <div class="lt lt-red" id="lt-pb">P-BRK</div>
          <div class="lt" id="lt-mb">M-BRK</div>
          <div class="lt lt-green" id="lt-cc">CRUISE</div>
          <div class="lt" id="lt-diff">DIFF</div>
          <div class="lt" id="lt-wip">WIPER</div>
        </div>
      </div>
      <div class="warn-strip db-card">
        <div class="card-lbl">WARNINGS</div>
        <div class="warn-row">
          <div class="warn-chip" id="w-fuel">FUEL</div>
          <div class="warn-chip" id="w-oil">OIL PRES</div>
          <div class="warn-chip" id="w-water">OVERTEMP</div>
          <div class="warn-chip" id="w-air">AIR PRES</div>
          <div class="warn-chip" id="w-airemg">AIR EMRG</div>
          <div class="warn-chip" id="w-bat">BATTERY</div>
          <div class="warn-chip" id="w-adblue">ADBLUE</div>
        </div>
      </div>
    </div>
    <!-- Row 4: Wear -->
    <div class="db-row4">
      <span class="card-lbl" style="white-space:nowrap">WEAR</span>
      <div class="wear-items">
        <div class="wear-item"><span class="wear-lbl">ENG</span><div class="wear-bar-track"><div class="bar-fill bar-wear" id="wear-eng"></div></div><span class="wear-pct" id="wear-eng-p">0%</span></div>
        <div class="wear-item"><span class="wear-lbl">TRANS</span><div class="wear-bar-track"><div class="bar-fill bar-wear" id="wear-trn"></div></div><span class="wear-pct" id="wear-trn-p">0%</span></div>
        <div class="wear-item"><span class="wear-lbl">CABIN</span><div class="wear-bar-track"><div class="bar-fill bar-wear" id="wear-cbn"></div></div><span class="wear-pct" id="wear-cbn-p">0%</span></div>
        <div class="wear-item"><span class="wear-lbl">CHSS</span><div class="wear-bar-track"><div class="bar-fill bar-wear" id="wear-chs"></div></div><span class="wear-pct" id="wear-chs-p">0%</span></div>
        <div class="wear-item"><span class="wear-lbl">WHEEL</span><div class="wear-bar-track"><div class="bar-fill bar-wear" id="wear-whl"></div></div><span class="wear-pct" id="wear-whl-p">0%</span></div>
      </div>
    </div>
  </div>
</div>

<!-- Toolbar (on waiting screen only) -->
<div class="toolbar" id="main-toolbar">
  <button class="icon-btn" onclick="openExtract()" title="Extract Resources">
    <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
      <path d="M21 15v4a2 2 0 01-2 2H5a2 2 0 01-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/>
    </svg>
  </button>
  <button class="icon-btn" onclick="openSettings(false)" title="Settings">
    <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
      <circle cx="12" cy="12" r="3"/>
      <path d="M12 1v2M12 21v2M4.22 4.22l1.42 1.42M18.36 18.36l1.42 1.42M1 12h2M21 12h2M4.22 19.78l1.42-1.42M18.36 5.64l1.42-1.42"/>
    </svg>
  </button>
</div>

<!-- Settings overlay -->
<div class="overlay" id="settings-overlay" onclick="onSettingsOverlayClick(event)">
  <div class="panel">
    <div class="panel-header"><h2>Settings</h2><button class="close-btn" onclick="closeSettings()">&#x2715;</button></div>
    <div class="panel-body">
      <div class="welcome" id="welcome">
        Welcome! Specify the path to your <b>Euro Truck Simulator&nbsp;2</b> folder so PitWall can install the telemetry plugin.
      </div>
      <div class="field">
        <label>Euro Truck Simulator 2 Path</label>
        <div class="input-row">
          <input type="text" id="ets2-path" placeholder="C:\Program Files (x86)\Steam\steamapps\common\Euro Truck Simulator 2"/>
          <button class="btn" onclick="browse()">Browse&#x2026;</button>
        </div>
        <div class="field-actions">
          <button class="btn" onclick="autoDetect()">Auto-detect</button>
          <div class="status-row" id="settings-status"></div>
        </div>
      </div>
      <div class="section-divider"></div>
      <div class="field">
        <label>Plugin</label>
        <div style="display:flex;align-items:center;gap:8px;flex-wrap:wrap">
          <button class="btn success-btn" onclick="installPlugin()">Install Plugin</button>
          <div class="status-row" id="install-status"></div>
        </div>
        <div class="section-desc">Installs <code style="font-family:'Cascadia Code','Consolas',monospace;font-size:11px">ets2-pitwall.dll</code> directly to <code style="font-family:'Cascadia Code','Consolas',monospace;font-size:11px">bin\win_x64\plugins\</code>. Restart ETS2 after installing.</div>
      </div>
    </div>
    <div class="panel-footer">
      <button class="btn" onclick="closeSettings()">Cancel</button>
      <button class="btn primary" onclick="saveSettings()">Save</button>
    </div>
  </div>
</div>

<!-- Extract overlay -->
<div class="overlay" id="extract-overlay" onclick="onExtractOverlayClick(event)">
  <div class="panel">
    <div class="panel-header"><h2>Extract Resources</h2><button class="close-btn" onclick="closeExtract()">&#x2715;</button></div>
    <div class="panel-body">
      <p class="section-desc">Save bundled resources to disk for manual use.</p>
      <div class="resource-list">
        <div class="resource-item">
          <div class="resource-info">
            <div class="resource-name">ets2-pitwall.dll</div>
            <div class="resource-desc">ETS2 telemetry plugin &mdash; place in <code>&lt;ETS2&gt;\bin\win_x64\plugins\</code></div>
          </div>
          <button class="btn" onclick="extractResource('plugin_dll')">Extract</button>
        </div>
      </div>
      <div class="status-row" id="extract-status"></div>
    </div>
  </div>
</div>

)PW2" LR"PW3(<script>
const wv = window.chrome.webview;
let firstLaunch = false;

wv.addEventListener('message', e => {
  const m = e.data;
  switch (m.type) {
    case 'init':
      firstLaunch = m.firstLaunch;
      const ver = 'v' + m.version;
      document.getElementById('version').textContent = ver;
      document.getElementById('db-ver').textContent = ver;
      document.getElementById('ets2-path').value = m.config.ets2Path || '';
      if (firstLaunch) openSettings(true);
      break;
    case 'folderSelected': setPath(m.path); verifyPath(); break;
    case 'detected':
      if (m.path) { setPath(m.path); setSettingsStatus('ok', '\u2713 ETS2 found'); pathInput().className = 'valid'; }
      else setSettingsStatus('err', '\u2715 Not found \u2014 enter path manually');
      break;
    case 'pathValidated':
      if (m.valid) { setSettingsStatus('ok', '\u2713 Valid \u2014 eurotrucks2.exe found'); pathInput().className = 'valid'; }
      else { setSettingsStatus('err', '\u2715 eurotrucks2.exe not found'); pathInput().className = 'invalid'; }
      break;
    case 'settingsSaved': closeSettings(); break;
    case 'extractDone': setExtractStatus('ok', '\u2713 Saved as ' + m.name); break;
    case 'installResult':
      setInstallStatus(m.ok ? 'ok' : 'err', (m.ok ? '\u2713 ' : '\u2715 ') + m.msg);
      break;
    case 'telemetry': updateDashboard(m); break;
  }
});

// ── Settings ──────────────────────────────────────────────────────────────────
function pathInput() { return document.getElementById('ets2-path'); }
function setPath(p) { pathInput().value = p; }
function setSettingsStatus(type, text) {
  const el = document.getElementById('settings-status');
  el.className = 'status-row ' + type; el.textContent = text;
}
function setInstallStatus(type, text) {
  const el = document.getElementById('install-status');
  el.className = 'status-row ' + type; el.textContent = text;
}
function openSettings(isFirst) {
  document.getElementById('welcome').style.display = isFirst ? 'block' : 'none';
  document.getElementById('settings-overlay').classList.add('open');
}
function closeSettings() { document.getElementById('settings-overlay').classList.remove('open'); }
function onSettingsOverlayClick(e) { if (e.target === document.getElementById('settings-overlay')) closeSettings(); }
function browse() { wv.postMessage(JSON.stringify({ type: 'browseFolder' })); }
function autoDetect() { setSettingsStatus('', 'Searching\u2026'); wv.postMessage(JSON.stringify({ type: 'detectETS2' })); }
function verifyPath() {
  const path = pathInput().value.trim();
  if (!path) { setSettingsStatus('err', 'Enter a path first'); return; }
  setSettingsStatus('', 'Verifying\u2026');
  wv.postMessage(JSON.stringify({ type: 'validatePath', path }));
}
function saveSettings() { wv.postMessage(JSON.stringify({ type: 'saveSettings', ets2Path: pathInput().value.trim() })); }
function installPlugin() {
  setInstallStatus('', 'Installing\u2026');
  wv.postMessage(JSON.stringify({ type: 'installPlugin' }));
}
let verifyTimer = null;
pathInput().addEventListener('input', () => {
  setSettingsStatus('', ''); pathInput().className = '';
  clearTimeout(verifyTimer);
  const path = pathInput().value.trim();
  if (path) verifyTimer = setTimeout(verifyPath, 500);
});

// ── Extract ───────────────────────────────────────────────────────────────────
function setExtractStatus(type, text) {
  const el = document.getElementById('extract-status');
  el.className = 'status-row ' + type; el.textContent = text;
}
function openExtract() { setExtractStatus('', ''); document.getElementById('extract-overlay').classList.add('open'); }
function closeExtract() { document.getElementById('extract-overlay').classList.remove('open'); }
function onExtractOverlayClick(e) { if (e.target === document.getElementById('extract-overlay')) closeExtract(); }
function extractResource(id) { wv.postMessage(JSON.stringify({ type: 'extractResource', id })); }

// ── Dashboard ─────────────────────────────────────────────────────────────────
function el(id) { return document.getElementById(id); }
function setTxt(id, v) { const e = el(id); if (e) e.textContent = v; }
function setBar(id, pct) { const e = el(id); if (e) e.style.width = Math.min(100, Math.max(0, pct)) + '%'; }
function setOn(id, on, cls) { const e = el(id); if (e) e.classList.toggle(cls || 'on', !!on); }

function gearLabel(d) {
  if (!d.engine_on) return '—';
  const g = d.gear_dash !== 0 ? d.gear_dash : d.gear;
  if (g < 0) return 'R';
  if (g === 0) return 'N';
  return String(g);
}

function updateDashboard(d) {
  const active = d.sdk_active;
  // Screen switch
  const mainEl = el('main'), dashEl = el('dashboard'), tbEl = el('main-toolbar');
  if (active) {
    mainEl.style.display = 'none'; dashEl.style.display = 'flex'; tbEl.style.display = 'none';
  } else {
    mainEl.style.display = ''; dashEl.style.display = 'none'; tbEl.style.display = '';
    el('conn-dot').className = 'conn-dot';
    setTxt('conn-text', 'Waiting for ETS2\u2026');
    return;
  }
  // Status bar
  const dot = el('db-dot'), stxt = el('db-status-txt');
  if (d.paused) { dot.className = 'db-dot paused'; stxt.textContent = 'PAUSED'; }
  else          { dot.className = 'db-dot live';   stxt.textContent = 'LIVE';   }
  // Speed
  setTxt('spd', d.speed_kmh.toFixed(1));
  const limKmh = Math.round(d.spd_limit_kmh);
  setTxt('limit-box', limKmh > 0 ? String(limKmh) : '—');
  // RPM
  const rPct = d.rpm_max > 0 ? (d.rpm / d.rpm_max * 100) : 0;
  setBar('rpm-bar', rPct);
  setTxt('rpm-val', Math.round(d.rpm));
  setTxt('rpm-max', Math.round(d.rpm_max));
  // Cruise
  const crEl = el('cruise-row');
  if (d.cruise_on) { crEl.style.color = 'var(--success)'; crEl.textContent = d.cruise_kmh.toFixed(0) + ' km/h'; }
  else             { crEl.style.color = 'var(--muted)';   crEl.textContent = '—'; }
  // Gear
  const gd = el('gear-disp'), gl = gearLabel(d);
  gd.textContent = gl;
  gd.className = 'gear-disp' + (d.gear < 0 ? ' reverse' : d.gear === 0 ? ' neutral' : '');
  // Inputs
  setBar('th-bar', d.throttle * 100);
  setBar('br-bar', d.brake * 100);
  setBar('cl-bar', d.clutch * 100);
  el('steer-dot').style.left = ((d.steer + 1) / 2 * 100) + '%';
  // Fuel
  const fPct = d.fuel_cap > 0 ? (d.fuel / d.fuel_cap * 100) : 0;
  setBar('fuel-bar', fPct);
  setTxt('fuel-val', d.fuel.toFixed(1));
  setTxt('fuel-cap', Math.round(d.fuel_cap));
  setTxt('fuel-range', d.fuel_range.toFixed(0));
  setTxt('fuel-avg', d.fuel_avg > 0 ? d.fuel_avg.toFixed(2) : '—');
  // Engine
  setTxt('oil-temp',   d.oil_temp.toFixed(1));
  setTxt('oil-pres',   d.oil_pres.toFixed(1));
  setTxt('water-temp', d.water_temp.toFixed(1));
  setTxt('brake-temp', d.brake_temp.toFixed(1));
  setTxt('air-pres',   d.air_pres > 0 ? d.air_pres.toFixed(0) : '—');
  setTxt('battery',    d.battery.toFixed(1));
  // Navigation
  setTxt('nav-dist', d.route_km > 0 ? d.route_km.toFixed(1) : '—');
  const route = (d.source_city && d.dest_city) ? d.source_city + ' \u2192 ' + d.dest_city : '';
  setTxt('nav-route', route);
  setTxt('odometer', d.odometer.toFixed(0));
  // Lights
  setOn('lt-park', d.lt_park,  'on'); setOn('lt-low',  d.lt_low,  'on');
  setOn('lt-high', d.lt_high,  'on'); setOn('lt-bcn',  d.lt_beacon,'on');
  setOn('lt-brake',d.lt_brake, 'on'); setOn('lt-rev',  d.lt_reverse,'on');
  setOn('lt-bl',   d.blink_l,  'on'); setOn('lt-br',   d.blink_r,  'on');
  setOn('lt-haz',  d.hazard,   'on'); setOn('lt-pb',   d.park_brake,'on');
  setOn('lt-mb',   d.motor_brake,'on'); setOn('lt-cc',  d.cruise_on, 'on');
  setOn('lt-diff', d.diff_lock,'on'); setOn('lt-wip',  d.wipers,   'on');
  // Warnings
  setOn('w-fuel',   d.fuel_warn,  'active'); setOn('w-oil',    d.oil_warn,  'active');
  setOn('w-water',  d.water_warn, 'active'); setOn('w-air',    d.air_warn,  'active');
  setOn('w-airemg', d.air_emerg,  'active'); setOn('w-bat',    d.bat_warn,  'active');
  setOn('w-adblue', d.adblue_warn,'active');
  // Wear
  function setWear(barId, pctId, v) {
    const p = Math.round(v * 100);
    setBar(barId, p); setTxt(pctId, p + '%');
  }
  setWear('wear-eng','wear-eng-p', d.wear_engine);
  setWear('wear-trn','wear-trn-p', d.wear_trans);
  setWear('wear-cbn','wear-cbn-p', d.wear_cabin);
  setWear('wear-chs','wear-chs-p', d.wear_chassis);
  setWear('wear-whl','wear-whl-p', d.wear_wheels);
}
</script></body></html>
)PW3");

// ───────────── Window ────────────────────────────────────────────────────────

static void ResizeWebView() {
    if (!g_controller) return;
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    g_controller->put_Bounds(rc);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:    ResizeWebView(); break;
    case WM_TIMER:
        if (wp == TIMER_TELEMETRY) TelemetryPoll();
        break;
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_TELEMETRY);
        TelemetryClose();
        PostQuitMessage(0);
        break;
    default: return DefWindowProcW(hwnd, msg, wp, lp);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    g_firstLaunch = !ConfigExists();
    if (!g_firstLaunch) g_config = LoadConfig();
    else                SaveConfig(g_config);

    WNDCLASSEXW wc   = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(10, 10, 12));
    wc.lpszClassName = L"PitWallETS2";
    RegisterClassExW(&wc);

    g_hwnd = CreateWindowExW(0, L"PitWallETS2", L"PitWall ETS2",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 800,
        nullptr, nullptr, hInst, nullptr);
    ShowWindow(g_hwnd, nCmdShow);

    CreateCoreWebView2EnvironmentWithOptions(nullptr, nullptr, nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT, ICoreWebView2Environment* env) -> HRESULT {
                return env->CreateCoreWebView2Controller(g_hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT hr, ICoreWebView2Controller* ctrl) -> HRESULT {
                            if (FAILED(hr) || !ctrl) {
                                MessageBoxW(g_hwnd,
                                    L"WebView2 Runtime not found.\n"
                                    L"Update Microsoft Edge or install the WebView2 Runtime.",
                                    L"PitWall ETS2", MB_ICONERROR);
                                PostQuitMessage(1);
                                return hr;
                            }
                            g_controller = ctrl;
                            ctrl->get_CoreWebView2(&g_webview);

                            ComPtr<ICoreWebView2Settings> settings;
                            g_webview->get_Settings(&settings);
                            settings->put_AreDefaultContextMenusEnabled(FALSE);
                            settings->put_AreDevToolsEnabled(FALSE);

                            g_webview->add_WebMessageReceived(
                                Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                    [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                                        LPWSTR raw = nullptr;
                                        args->TryGetWebMessageAsString(&raw);
                                        if (raw) { OnWebMessage(raw); CoTaskMemFree(raw); }
                                        return S_OK;
                                    }).Get(), nullptr);

                            g_webview->add_NavigationCompleted(
                                Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                    [](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                                        SendInit();
                                        SetTimer(g_hwnd, TIMER_TELEMETRY, 50, nullptr); // 20 Hz
                                        return S_OK;
                                    }).Get(), nullptr);

                            ResizeWebView();
                            g_webview->NavigateToString(UI_HTML.c_str());
                            return S_OK;
                        }).Get());
            }).Get());

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return (int)msg.wParam;
}
