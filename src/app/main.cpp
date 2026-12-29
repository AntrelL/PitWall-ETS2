// Window, WebView2 hosting and system dialogs. All behaviour lives in App.
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include "WebView2.h"
#include "app.h"
#include "lang.h"
#include "resources.h"

using namespace pitwall;

namespace {
// Every window shows the complete interface; they differ only by the open page.
struct Window {
    int id = 0;
    HWND hwnd = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* view = nullptr;
    std::string page = "race";
    Json params = nullptr;
    bool main = false, fullscreen = false;
    WINDOWPLACEMENT before{};                 // placement to return to from full screen
};
struct Options { fs::path data; bool demo = false; std::string selftest, connect; SIZE size{0, 0}; };   // selftest: part to run

Options g_options;
std::vector<std::unique_ptr<Window>> g_windows;
ICoreWebView2Environment* g_environment;
std::unique_ptr<App> g_app;
std::chrono::steady_clock::time_point g_lastTick;
int g_nextId = 1;
bool g_closing = false;

Window* find(int id) { for (auto& w : g_windows) if (w->id == id) return w.get(); return nullptr; }
Window* find(HWND h) { for (auto& w : g_windows) if (w->hwnd == h) return w.get(); return nullptr; }
Window* mainWindow() { return g_windows.empty() ? nullptr : g_windows.front().get(); }

std::wstring wide(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}
std::string utf8(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}
std::string resource(int id) {
    const HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));
    if (!r) return {};
    return {static_cast<const char*>(LockResource(LoadResource(nullptr, r))), SizeofResource(nullptr, r)};
}

// Minimal COM callback: WebView2 handlers have exactly one method, Invoke.
// The IID is explicit because __uuidof does not know WebView2 interfaces under mingw.
template <class I, const IID& Id, class... A> class Handler final : public I {
public:
    explicit Handler(std::function<HRESULT(A...)> f) : f_(std::move(f)) {}
    HRESULT STDMETHODCALLTYPE Invoke(A... a) override { return f_(a...); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == Id || id == IID_IUnknown) { *out = static_cast<I*>(this); AddRef(); return S_OK; }
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { const ULONG n = --refs_; if (!n) delete this; return n; }
private:
    std::function<HRESULT(A...)> f_;
    std::atomic<ULONG> refs_{0};
};

void fatal(const wchar_t* text, const wchar_t* russian) { MessageBoxW(GetActiveWindow(), systemIsRussian() ? russian : text, L"PitWall", MB_ICONERROR); PostQuitMessage(1); }

fs::path fileDialog(bool save, bool folder, const std::string& name) {
    IFileDialog* d = nullptr;
    if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return {};
    DWORD o = 0; d->GetOptions(&o);
    d->SetOptions(o | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : 0));
    if (!name.empty()) {
        d->SetFileName(wide(name).c_str());
        const std::wstring ext = pathFromUtf8(name).extension().wstring();
        if (ext.size() > 1) d->SetDefaultExtension(ext.c_str() + 1);
    }
    fs::path result;
    IShellItem* item = nullptr;
    if (SUCCEEDED(d->Show(GetActiveWindow())) && SUCCEEDED(d->GetResult(&item))) {
        PWSTR p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { result = p; CoTaskMemFree(p); }
        item->Release();
    }
    d->Release();
    return result;
}

void resize(Window& w) { if (w.controller) { RECT r; GetClientRect(w.hwnd, &r); w.controller->put_Bounds(r); } }

// ---- layout -----------------------------------------------------------------

void saveLayout() {
    if (!g_app || g_closing || !g_options.selftest.empty()) return;
    Json out = Json::array();
    for (const auto& w : g_windows) {
        WINDOWPLACEMENT p = w->before;
        if (!w->fullscreen) { p.length = sizeof p; GetWindowPlacement(w->hwnd, &p); }
        // rcNormalPosition uses workspace coordinates: shift them by the taskbar offset of the monitor.
        MONITORINFO mi{}; mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(w->hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        const RECT& r = p.rcNormalPosition;
        const LONG dx = mi.rcWork.left - mi.rcMonitor.left, dy = mi.rcWork.top - mi.rcMonitor.top;
        const bool maximized = p.showCmd == SW_SHOWMAXIMIZED || (p.showCmd == SW_SHOWMINIMIZED && (p.flags & WPF_RESTORETOMAXIMIZED));
        out.push_back({{"page", w->page}, {"x", r.left + dx}, {"y", r.top + dy}, {"w", r.right - r.left}, {"h", r.bottom - r.top},
                       {"maximized", maximized}, {"fullscreen", w->fullscreen}, {"monitor", {mi.rcMonitor.left, mi.rcMonitor.top}}});
    }
    g_app->setLayout(out);
}

void setFullscreen(Window& w, bool on) {
    if (w.fullscreen == on) return;
    const DWORD style = GetWindowLongW(w.hwnd, GWL_STYLE);
    if (on) {
        w.before.length = sizeof w.before;
        GetWindowPlacement(w.hwnd, &w.before);
        MONITORINFO mi{}; mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(w.hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        const RECT& r = mi.rcMonitor;
        w.fullscreen = true;
        SetWindowLongW(w.hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(w.hwnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        w.fullscreen = false;
        SetWindowLongW(w.hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(w.hwnd, &w.before);
        SetWindowPos(w.hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
}

std::vector<MONITORINFO> monitors() {
    std::vector<MONITORINFO> out;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL {
        MONITORINFO mi{}; mi.cbSize = sizeof mi;
        if (GetMonitorInfoW(m, &mi)) reinterpret_cast<std::vector<MONITORINFO>*>(p)->push_back(mi);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    // The widest screen goes first: it gets the main window.
    std::stable_sort(out.begin(), out.end(), [](const MONITORINFO& a, const MONITORINFO& b) {
        const auto aspect = [](const RECT& r) { return double(r.right - r.left) / (r.bottom - r.top); };
        return aspect(a.rcMonitor) > aspect(b.rcMonitor);
    });
    return out;
}

void maximizeOn(Window& w, const MONITORINFO& m) {
    setFullscreen(w, false);
    ShowWindow(w.hwnd, SW_RESTORE);
    const RECT& r = m.rcWork;
    const int cx = (r.right - r.left) * 4 / 5, cy = (r.bottom - r.top) * 4 / 5;
    SetWindowPos(w.hwnd, nullptr, r.left + cx / 8, r.top + cy / 8, cx, cy, SWP_NOZORDER);
    ShowWindow(w.hwnd, SW_MAXIMIZE);
}

// ---- web view -----------------------------------------------------------------

void attachView(Window& w) {
    if (!g_environment) return;
    const int id = w.id;
    g_environment->CreateCoreWebView2Controller(w.hwnd,
        new Handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller*>([id](HRESULT hr, ICoreWebView2Controller* c) {
            Window* w = find(id);
            if (!w) { if (c) c->Close(); return S_OK; }          // closed before the view was ready
            if (FAILED(hr) || !c) { fatal(L"Could not create the WebView2 window.", L"Не удалось создать окно WebView2."); return S_OK; }
            w->controller = c; c->AddRef();
            c->get_CoreWebView2(&w->view);
            ICoreWebView2Controller2* c2 = nullptr;
            if (SUCCEEDED(c->QueryInterface(IID_ICoreWebView2Controller2, reinterpret_cast<void**>(&c2)))) {
                c2->put_DefaultBackgroundColor({255, 14, 17, 21}); c2->Release();
            }
            ICoreWebView2Settings* s = nullptr;
            w->view->get_Settings(&s);
            s->put_AreDefaultContextMenusEnabled(FALSE);
            s->put_IsStatusBarEnabled(FALSE);
            s->put_IsZoomControlEnabled(FALSE);
            s->put_AreDevToolsEnabled(!g_options.selftest.empty());
            s->Release();
            EventRegistrationToken token;
            w->view->add_WebMessageReceived(new Handler<ICoreWebView2WebMessageReceivedEventHandler, IID_ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*>(
                [id](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) {
                    LPWSTR raw = nullptr;
                    if (SUCCEEDED(a->TryGetWebMessageAsString(&raw)) && raw) { g_app->onMessage(id, utf8(raw)); CoTaskMemFree(raw); }
                    return S_OK;
                }), &token);
            std::string html = resource(RES_HTML);
            const auto put = [&html](const std::string& mark, const std::string& text) { const size_t p = html.find(mark); if (p != std::string::npos) html.replace(p, mark.size(), text); };
            put("/*CSS*/", resource(RES_CSS));
            put("/*BOOT*/", "const BOOT=" + Json{{"id", id}, {"main", w->main}, {"page", w->page}, {"params", w->params}, {"lang", g_app->english() ? "en" : "ru"}}.dump() + ";");
            put("/*JS*/", resource(RES_JS));
            resize(*w);
            // The microphone and the audio thread exist only on secure pages, so the page gets an https address that is answered right here.
            w->view->AddWebResourceRequestedFilter(L"https://pitwall.invalid/*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
            w->view->add_WebResourceRequested(new Handler<ICoreWebView2WebResourceRequestedEventHandler, IID_ICoreWebView2WebResourceRequestedEventHandler, ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs*>(
                [html](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* a) {
                    IStream* body = SHCreateMemStream(reinterpret_cast<const BYTE*>(html.data()), UINT(html.size()));
                    ICoreWebView2WebResourceResponse* answer = nullptr;
                    if (body && SUCCEEDED(g_environment->CreateWebResourceResponse(body, 200, L"OK", L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store", &answer))) { a->put_Response(answer); answer->Release(); }
                    if (body) body->Release();
                    return S_OK;
                }), &token);
            w->view->add_PermissionRequested(new Handler<ICoreWebView2PermissionRequestedEventHandler, IID_ICoreWebView2PermissionRequestedEventHandler, ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs*>(
                [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* a) {
                    COREWEBVIEW2_PERMISSION_KIND kind{};
                    a->get_PermissionKind(&kind);
                    a->put_State(kind == COREWEBVIEW2_PERMISSION_KIND_MICROPHONE ? COREWEBVIEW2_PERMISSION_STATE_ALLOW : COREWEBVIEW2_PERMISSION_STATE_DENY);
                    return S_OK;
                }), &token);
            w->view->Navigate(L"https://pitwall.invalid/");
            return S_OK;
        }));
}

LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);

Window& openWindow(const std::string& page, const Json& params, const Json& place) {
    g_windows.push_back(std::make_unique<Window>());
    Window& w = *g_windows.back();
    w.id = g_nextId++;
    w.main = g_windows.size() == 1;
    w.page = page;
    w.params = params;
    const UINT dpi = GetDpiForSystem();
    int x = CW_USEDEFAULT, y = CW_USEDEFAULT, cx = MulDiv(1440, dpi, 96), cy = MulDiv(900, dpi, 96);
    if (g_options.size.cx) {
        RECT r{0, 0, g_options.size.cx, g_options.size.cy};
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        x = y = 0; cx = r.right - r.left; cy = r.bottom - r.top;
    }
    bool maximized = false, fullscreen = false;
    if (place.is_object()) {
        RECT r{place.value("x", 0), place.value("y", 0), 0, 0};
        r.right = r.left + place.value("w", cx); r.bottom = r.top + place.value("h", cy);
        // The monitor may be gone since the last launch.
        if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) { x = r.left; y = r.top; cx = r.right - r.left; cy = r.bottom - r.top; }
        maximized = place.value("maximized", false);
        fullscreen = place.value("fullscreen", false);
    }
    w.hwnd = CreateWindowExW(0, L"PitWallMain", L"PitWall", WS_OVERLAPPEDWINDOW, x, y, cx, cy, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(w.hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    ShowWindow(w.hwnd, !g_options.selftest.empty() ? SW_SHOWNOACTIVATE : maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL);
    if (fullscreen) setFullscreen(w, true);
    attachView(w);
    return w;
}

void releaseView(Window& w) {
    if (w.view) { w.view->Release(); w.view = nullptr; }
    if (w.controller) { w.controller->Close(); w.controller->Release(); w.controller = nullptr; }
}

LRESULT CALLBACK windowProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    Window* w = find(h);
    switch (m) {
    case WM_SIZE:
        if (w && w->hwnd) { resize(*w); if (wp != SIZE_MINIMIZED) saveLayout(); }
        return 0;
    case WM_EXITSIZEMOVE: saveLayout(); return 0;
    case WM_GETMINMAXINFO: {
        const UINT dpi = GetDpiForWindow(h);
        // While a window is being created it has no handle in the list yet; it is the last one.
        const Window* self = w ? w : g_windows.empty() ? nullptr : g_windows.back().get();
        const bool panel = self && self->page.starts_with("panel:");
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {MulDiv(panel ? 180 : 960, dpi, 96), MulDiv(panel ? 120 : 640, dpi, 96)};
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_TIMER: {
        const auto now = std::chrono::steady_clock::now();
        const double dt = std::chrono::duration<double>(now - g_lastTick).count();
        g_lastTick = now;
        if (g_app) g_app->tick(dt);
        return 0;
    }
    case WM_CLOSE:
        if (w && w->main) {                       // the whole station closes and comes back next time
            saveLayout();
            g_closing = true;
            KillTimer(h, 1);
            for (auto& each : g_windows) { releaseView(*each); if (each.get() != w) DestroyWindow(each->hwnd); }
            DestroyWindow(h);
            PostQuitMessage(0);
        } else if (w) {
            releaseView(*w);
            DestroyWindow(h);
            std::erase_if(g_windows, [w](const auto& each) { return each.get() == w; });
            saveLayout();
        }
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// Methods window.* of the API.
Json windowCall(int id, const std::string& method, const Json& p) {
    Window* w = find(id);
    if (!w) return nullptr;
    if (method == "window.page") {
        w->page = p.at("page");
        SetWindowTextW(w->hwnd, wide(p.at("title").get<std::string>() + " - PitWall").c_str());
        saveLayout();
        return true;
    }
    if (method == "window.open") {
        // Cascade from the caller, or straight to a free monitor when there is one.
        const auto all = monitors();
        const HMONITOR mine = MonitorFromWindow(w->hwnd, MONITOR_DEFAULTTONEAREST);
        const std::string page = p.at("page");
        if (page.starts_with("panel:")) {                          // exactly the size of the panel, next to the caller
            for (const auto& each : g_windows) if (each->page == page) { SetForegroundWindow(each->hwnd); return each->id; }
            const Json size = p.value("params", Json::object());
            const UINT dpi = GetDpiForWindow(w->hwnd);
            RECT r{0, 0, size.value("w", 960), size.value("h", 480)}, from;
            AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
            GetWindowRect(w->hwnd, &from);
            Window& created = openWindow(page, nullptr, {{"x", from.left + 60}, {"y", from.top + 60}, {"w", r.right - r.left}, {"h", r.bottom - r.top}});
            saveLayout();
            return created.id;
        }
        Window& created = openWindow(page, p.value("params", Json()), nullptr);
        if (g_options.selftest.empty())
            for (const MONITORINFO& m : all) {
                const HMONITOR other = MonitorFromRect(&m.rcMonitor, MONITOR_DEFAULTTONEAREST);
                const bool busy = std::any_of(g_windows.begin(), g_windows.end(), [&](const auto& each) { return each.get() != &created && MonitorFromWindow(each->hwnd, MONITOR_DEFAULTTONEAREST) == other; });
                if (other != mine && !busy) { maximizeOn(created, m); break; }
            }
        saveLayout();
        return created.id;
    }
    if (method == "window.fullscreen") { setFullscreen(*w, !w->fullscreen); saveLayout(); return w->fullscreen; }
    if (method == "window.close") { if (!w->main) PostMessageW(w->hwnd, WM_CLOSE, 0, 0); return !w->main; }
    if (method == "window.list") {
        Json windows = Json::array(), screens = Json::array();
        for (const auto& each : g_windows) {
            RECT r; GetWindowRect(each->hwnd, &r);
            windows.push_back({{"id", each->id}, {"page", each->page}, {"main", each->main}, {"rect", {r.left, r.top, r.right, r.bottom}}});
        }
        for (const MONITORINFO& m : monitors()) screens.push_back({{"w", m.rcMonitor.right - m.rcMonitor.left}, {"h", m.rcMonitor.bottom - m.rcMonitor.top}, {"primary", !!(m.dwFlags & MONITORINFOF_PRIMARY)}});
        return {{"windows", windows}, {"monitors", screens}};
    }
    if (method == "window.arrange") {
        const auto all = monitors();
        if (all.size() < 2) throw std::runtime_error("Второй монитор не найден");
        maximizeOn(*mainWindow(), all[0]);
        for (size_t i = 1; i < all.size(); ++i) {
            if (g_windows.size() <= i) openWindow(p.value("page", "board"), nullptr, nullptr);
            maximizeOn(*g_windows[i], all[i]);
        }
        saveLayout();
        return true;
    }
    throw std::runtime_error("Неизвестный метод " + method);
}

void capture(ICoreWebView2* view, const fs::path& file, std::function<void(bool)> done) {
    IStream* stream = nullptr;
    std::error_code ec; fs::create_directories(file.parent_path(), ec);
    if (!view || FAILED(SHCreateStreamOnFileEx(file.c_str(), STGM_CREATE | STGM_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &stream))) { done(false); return; }
    view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream,
        new Handler<ICoreWebView2CapturePreviewCompletedHandler, IID_ICoreWebView2CapturePreviewCompletedHandler, HRESULT>([stream, done](HRESULT hr) { stream->Release(); done(SUCCEEDED(hr)); return S_OK; }));
}

void startEnvironment() {
    // The radio has to work while the game covers the window, and to sound before the first click.
    wchar_t given[1024] = L"";
    GetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", given, 1024);
    SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", (std::wstring(L"--autoplay-policy=no-user-gesture-required --disable-features=CalculateNativeWinOcclusion --disable-backgrounding-occluded-windows --disable-renderer-backgrounding --disable-background-timer-throttling ") + given).c_str());
    // The loader is a tiny Microsoft DLL; it travels inside the exe.
    const std::string loader = resource(RES_LOADER);
    const fs::path file = g_options.data / "WebView2Loader.dll";
    if (readFile(file) != loader) writeFileAtomic(file, loader);
    const HMODULE dll = LoadLibraryW(file.c_str());
    using Create = HRESULT(STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    const auto create = dll ? reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dll, "CreateCoreWebView2EnvironmentWithOptions"))) : nullptr;
    if (!create) return fatal(L"Could not load WebView2Loader.dll", L"Не удалось загрузить WebView2Loader.dll");
    const HRESULT hr = create(nullptr, (g_options.data / "webview").c_str(), nullptr,
        new Handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment*>([](HRESULT hr, ICoreWebView2Environment* env) {
            if (FAILED(hr) || !env) { fatal(L"Could not start WebView2. Update Microsoft Edge.", L"Не удалось запустить WebView2. Обновите Microsoft Edge."); return S_OK; }
            g_environment = env; env->AddRef();
            for (auto& w : g_windows) attachView(*w);
            g_lastTick = std::chrono::steady_clock::now();
            if (mainWindow()) SetTimer(mainWindow()->hwnd, 1, 15, nullptr);
            return S_OK;
        }));
    if (FAILED(hr)) fatal(L"WebView2 Runtime is missing. Update Microsoft Edge.", L"Не найден WebView2 Runtime. Обновите Microsoft Edge.");
}
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    Options& opt = g_options;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--demo") opt.demo = true;
        else if (a == L"--selftest" && i + 1 < argc) { opt.selftest = utf8(argv[++i]); opt.demo = opt.selftest != "world"; }
        else if (a == L"--connect" && i + 1 < argc) opt.connect = utf8(argv[++i]);      // invitation of a driver
        else if (a == L"--data" && i + 1 < argc) opt.data = fs::absolute(argv[++i]);
        else if (a == L"--wait" && i + 1 < argc) {               // started by the updater: let the old copy finish
            if (const HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, DWORD(_wtoi(argv[++i])))) { WaitForSingleObject(old, 15000); CloseHandle(old); }
        }
        else if (a == L"--size" && i + 2 < argc) { opt.size.cx = _wtoi(argv[++i]); opt.size.cy = _wtoi(argv[++i]); }
    }
    LocalFree(argv);
    if (opt.data.empty()) {
        PWSTR p = nullptr;
        SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p);
        opt.data = fs::path(p) / "PitWall-ETS2";
        CoTaskMemFree(p);
    }
    std::error_code ec; fs::create_directories(opt.data, ec);
    Updater::cleanUp();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    wc.hIconSm = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.hbrBackground = CreateSolidBrush(RGB(14, 17, 21));
    wc.lpszClassName = L"PitWallMain";
    RegisterClassExW(&wc);

    Host host;
    host.post = [](int id, const std::string& t) {
        const std::wstring text = wide(t);
        for (auto& w : g_windows) if (w->view && (!id || w->id == id)) w->view->PostWebMessageAsJson(text.c_str());
    };
    host.window = windowCall;
    host.phonePage = [&] { std::string page = resource(RES_PHONE); page.replace(page.find("/*PANEL*/"), 9, resource(RES_PANEL)); return page; }();
    host.pickFolder = [] { return fileDialog(false, true, ""); };
    host.pickFile = [](const std::string& name, bool save) { return fileDialog(save, false, name); };
    host.capture = [](int id, const std::string& name, std::function<void(bool)> done) { const Window* w = find(id); capture(w ? w->view : nullptr, g_options.data / "shots" / (name + ".png"), std::move(done)); };
    host.quit = [](int code) { saveLayout(); g_closing = true; PostQuitMessage(code); };
    host.launch = [](const fs::path& data, const std::string& invite) {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --data \"" + data.wstring() + L"\" --connect \"" + wide(invite) + L"\"";
        STARTUPINFOW si{}; si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) throw std::runtime_error("Не удалось запустить вторую копию программы");
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    };
    g_app = std::make_unique<App>(host, opt.data, resource(RES_PLUGIN), opt.demo, opt.selftest, opt.connect);

    const Json layout = g_app->layout();
    if (layout.is_array() && !layout.empty()) for (const Json& w : layout) openWindow(w.value("page", "race"), nullptr, w);
    else openWindow("race", nullptr, nullptr);
    startEnvironment();

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_closing = true;
    for (auto& w : g_windows) releaseView(*w);
    g_app.reset();
    if (g_environment) g_environment->Release();
    CoUninitialize();
    return int(m.wParam);
}
