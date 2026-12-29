// Window, WebView2 hosting and system dialogs. All behaviour lives in App.
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <atomic>
#include <chrono>
#include "WebView2.h"
#include "app.h"
#include "resources.h"

using namespace pitwall;

namespace {
HWND g_hwnd;
ICoreWebView2Controller* g_controller;
ICoreWebView2* g_view;
std::unique_ptr<App> g_app;
std::chrono::steady_clock::time_point g_lastTick;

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

void fatal(const wchar_t* text) { MessageBoxW(g_hwnd, text, L"PitWall ETS2", MB_ICONERROR); PostQuitMessage(1); }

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
    if (SUCCEEDED(d->Show(g_hwnd)) && SUCCEEDED(d->GetResult(&item))) {
        PWSTR p = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { result = p; CoTaskMemFree(p); }
        item->Release();
    }
    d->Release();
    return result;
}

void resize() { if (g_controller) { RECT r; GetClientRect(g_hwnd, &r); g_controller->put_Bounds(r); } }

LRESULT CALLBACK windowProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: resize(); return 0;
    case WM_GETMINMAXINFO: {
        const UINT dpi = GetDpiForWindow(h);
        reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {MulDiv(1100, dpi, 96), MulDiv(700, dpi, 96)};
        return 0;
    }
    case WM_DPICHANGED: {
        const RECT* r = reinterpret_cast<RECT*>(l);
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
    case WM_DESTROY: KillTimer(h, 1); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void capture(const fs::path& file, std::function<void(bool)> done) {
    IStream* stream = nullptr;
    std::error_code ec; fs::create_directories(file.parent_path(), ec);
    if (FAILED(SHCreateStreamOnFileEx(file.c_str(), STGM_CREATE | STGM_WRITE, FILE_ATTRIBUTE_NORMAL, TRUE, nullptr, &stream))) { done(false); return; }
    g_view->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream,
        new Handler<ICoreWebView2CapturePreviewCompletedHandler, IID_ICoreWebView2CapturePreviewCompletedHandler, HRESULT>([stream, done](HRESULT hr) { stream->Release(); done(SUCCEEDED(hr)); return S_OK; }));
}

struct Options { fs::path data; bool demo = false; std::string selftest; };   // selftest: name of the part to run

void startView(const Options& opt) {
    // The loader is a tiny Microsoft DLL; it travels inside the exe.
    const std::string loader = resource(RES_LOADER);
    const fs::path file = opt.data / "WebView2Loader.dll";
    if (readFile(file) != loader) writeFileAtomic(file, loader);
    const HMODULE dll = LoadLibraryW(file.c_str());
    using Create = HRESULT(STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    const auto create = dll ? reinterpret_cast<Create>(reinterpret_cast<void*>(GetProcAddress(dll, "CreateCoreWebView2EnvironmentWithOptions"))) : nullptr;
    if (!create) return fatal(L"Не удалось загрузить WebView2Loader.dll");

    const HRESULT hr = create(nullptr, (opt.data / "webview").c_str(), nullptr,
        new Handler<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment*>([opt](HRESULT hr, ICoreWebView2Environment* env) {
            if (FAILED(hr) || !env) { fatal(L"Не удалось запустить WebView2. Обновите Microsoft Edge."); return S_OK; }
            env->CreateCoreWebView2Controller(g_hwnd,
                new Handler<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller*>([opt](HRESULT hr, ICoreWebView2Controller* c) {
                    if (FAILED(hr) || !c) { fatal(L"Не удалось создать окно WebView2."); return S_OK; }
                    g_controller = c; c->AddRef();
                    c->get_CoreWebView2(&g_view);
                    ICoreWebView2Controller2* c2 = nullptr;
                    if (SUCCEEDED(c->QueryInterface(IID_ICoreWebView2Controller2, reinterpret_cast<void**>(&c2)))) {
                        c2->put_DefaultBackgroundColor({255, 15, 18, 22}); c2->Release();
                    }
                    ICoreWebView2Settings* s = nullptr;
                    g_view->get_Settings(&s);
                    s->put_AreDefaultContextMenusEnabled(FALSE);
                    s->put_IsStatusBarEnabled(FALSE);
                    s->put_IsZoomControlEnabled(FALSE);
                    s->put_AreDevToolsEnabled(!opt.selftest.empty());
                    s->Release();

                    Host host;
                    host.post = [](const std::string& t) { if (g_view) g_view->PostWebMessageAsJson(wide(t).c_str()); };
                    host.pickFolder = [] { return fileDialog(false, true, ""); };
                    host.pickFile = [](const std::string& name, bool save) { return fileDialog(save, false, name); };
                    host.capture = [opt](const std::string& name, std::function<void(bool)> done) { capture(opt.data / "shots" / (name + ".png"), std::move(done)); };
                    host.quit = [](int code) { PostQuitMessage(code); };
                    g_app = std::make_unique<App>(host, opt.data, resource(RES_PLUGIN), opt.demo, opt.selftest);

                    EventRegistrationToken token;
                    g_view->add_WebMessageReceived(new Handler<ICoreWebView2WebMessageReceivedEventHandler, IID_ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*>(
                        [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) {
                            LPWSTR raw = nullptr;
                            if (SUCCEEDED(a->TryGetWebMessageAsString(&raw)) && raw) { g_app->onMessage(utf8(raw)); CoTaskMemFree(raw); }
                            return S_OK;
                        }), &token);
                    std::string html = resource(RES_HTML);
                    const auto put = [&html](const std::string& mark, const std::string& text) { const size_t p = html.find(mark); if (p != std::string::npos) html.replace(p, mark.size(), text); };
                    put("/*CSS*/", resource(RES_CSS));
                    put("/*JS*/", resource(RES_JS));
                    resize();
                    g_view->NavigateToString(wide(html).c_str());
                    g_lastTick = std::chrono::steady_clock::now();
                    SetTimer(g_hwnd, 1, 15, nullptr);
                    return S_OK;
                }));
            return S_OK;
        }));
    if (FAILED(hr)) fatal(L"Не найден WebView2 Runtime. Обновите Microsoft Edge.");
}
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    Options opt;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--demo") opt.demo = true;
        else if (a == L"--selftest" && i + 1 < argc) { opt.demo = true; opt.selftest = utf8(argv[++i]); }
        else if (a == L"--data" && i + 1 < argc) opt.data = fs::absolute(argv[++i]);
    }
    LocalFree(argv);
    if (opt.data.empty()) {
        PWSTR p = nullptr;
        SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p);
        opt.data = fs::path(p) / "PitWall-ETS2";
        CoTaskMemFree(p);
    }
    std::error_code ec; fs::create_directories(opt.data, ec);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(15, 18, 22));
    wc.lpszClassName = L"PitWallMain";
    RegisterClassExW(&wc);
    const UINT dpi = GetDpiForSystem();
    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"PitWall ETS2", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             MulDiv(1440, dpi, 96), MulDiv(900, dpi, 96), nullptr, nullptr, inst, nullptr);
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    ShowWindow(g_hwnd, opt.selftest.empty() ? show : SW_SHOWNOACTIVATE);
    startView(opt);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    g_app.reset();
    if (g_controller) { g_controller->Close(); g_controller->Release(); }
    if (g_view) g_view->Release();
    CoUninitialize();
    return int(m.wParam);
}
