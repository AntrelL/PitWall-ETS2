#include "hud.h"
#include "lang.h"
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cstdio>

namespace pitwall {
using namespace Gdiplus;

static constexpr int kWidth = 620, kHeight = 190;

static std::wstring wide(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}
static std::string narrow(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
static std::wstring time(double t) {
    wchar_t b[32];
    const long long ms = std::llround(t * 1000);
    std::swprintf(b, 32, L"%lld:%02lld.%lld", ms / 60000, ms / 1000 % 60, ms % 1000 / 100);
    return b;
}

Hud::~Hud() { if (hwnd_) DestroyWindow(hwnd_); if (gdiplus_) GdiplusShutdown(gdiplus_); }

void Hud::startGraphics() {
    if (gdiplus_) return;
    GdiplusStartupInput in;
    ULONG_PTR token = 0;
    GdiplusStartup(&token, &in, nullptr);
    gdiplus_ = token;
}

void Hud::create() {
    startGraphics();
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"PitWallHud";
    RegisterClassW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            wc.lpszClassName, L"PitWall HUD", WS_POPUP, 0, 0, kWidth, kHeight, nullptr, nullptr, wc.hInstance, nullptr);
}

void Hud::setEnabled(bool on) { enabled_ = on; if (on && !hwnd_) create(); if (!on) hide(); }
void Hud::hide() { if (visible_) { ShowWindow(hwnd_, SW_HIDE); visible_ = false; } }
void Hud::message(const std::string& text, double seconds) { message_ = wide(text); messageUntil_ = GetTickCount64() + ULONGLONG(seconds * 1000); }

void Hud::update(const RaceEngine& e, const MotionSample& car, bool live) {
    const ULONGLONG now = GetTickCount64();
    const bool hasMessage = now < messageUntil_;
    const Phase phase = e.phase();
    if (phase == Phase::Running && wasLights_) goUntil_ = now + 1500;
    wasLights_ = phase == Phase::Lights;
    const bool racing = live && phase != Phase::NoTrack && phase != Phase::Idle;
    const bool guiding = live && !racing && target_;
    const bool show = enabled_ && hwnd_;
    if ((!show && dump_.empty()) || (!racing && !guiding && !hasMessage)) { hide(); return; }

    // Top centre of the monitor with the game, or of the primary one. Designed for 1080p.
    const HWND game = FindWindowW(L"prism3d", nullptr);
    MONITORINFO mi{}; mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(game ? game : GetDesktopWindow(), MONITOR_DEFAULTTOPRIMARY), &mi);
    const float scale = std::max(1.0f, float(mi.rcMonitor.bottom - mi.rcMonitor.top) / 1080);
    const int width = int(kWidth * scale), height = int(kHeight * scale);

    Bitmap bmp(width, height, PixelFormat32bppPARGB);
    Graphics g(&bmp);
    g.ScaleTransform(scale, scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    const Color ink(255, 240, 243, 246), dim(255, 160, 168, 178), red(255, 255, 70, 60), green(255, 60, 220, 130), amber(255, 255, 190, 60);
    const auto text = [&](const std::wstring& source, float size, RectF r, Color c, StringAlignment align = StringAlignmentNear) {
        const std::wstring s = english_ ? wide(english(narrow(source))) : source;
        Font font(L"Segoe UI", size, FontStyleBold, UnitPixel);
        SolidBrush brush(c);
        StringFormat f;
        f.SetAlignment(align); f.SetLineAlignment(StringAlignmentCenter); f.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(s.c_str(), -1, &font, r, &f, &brush);
    };
    // Arrow pointing where to steer; angle in degrees, clockwise from straight ahead.
    const auto arrow = [&](float cx, float cy, double angle, Color c) {
        const GraphicsState st = g.Save();
        g.TranslateTransform(cx, cy); g.RotateTransform(float(angle));
        const PointF p[] = {{0, -34}, {24, 24}, {0, 12}, {-24, 24}};
        SolidBrush b(c); g.FillPolygon(&b, p, 4);
        g.Restore(st);
    };
    const auto bearing = [&](Vec2 to) {
        return -wrapHalfTurn(dirToHeading(to - Vec2{car.x, car.z}) - car.heading) * 360;
    };

    SolidBrush panel(Color(205, 13, 16, 20));
    if (racing) {
        g.FillRectangle(&panel, 0, 0, kWidth, 120);
        const Track& t = *e.track();
        wchar_t b[96];
        if (phase == Phase::Running) {
            if (now < goUntil_) { SolidBrush go(Color(230, 20, 150, 80)); g.FillRectangle(&go, 0, 0, kWidth, 120); }
            text(time(e.elapsed()), 46, {18, 8, 240, 62}, ink);
            if (t.circuit) {
                if (t.laps) std::swprintf(b, 96, L"Круг %d / %d", std::min(e.lap() + 1, t.laps), t.laps); else std::swprintf(b, 96, L"Круг %d", e.lap() + 1);
                text(b, 20, {20, 74, 220, 32}, dim);
            }
            if (const auto d = e.delta()) {
                std::swprintf(b, 96, L"%+.2f", *d);
                text(b, 46, {250, 8, 190, 62}, *d <= 0 ? green : red, StringAlignmentCenter);
                text(L"к лучшему", 18, {250, 74, 190, 32}, dim, StringAlignmentCenter);
            }
            const Gate& n = t.gates[size_t(e.nextGate())];
            // Along the saved route, so the arrow follows the bends; without a route straight to the line.
            const auto guide = e.guide();
            arrow(500, 48, bearing(guide ? *guide : Vec2{n.x, n.z}), e.offRoute() ? red : amber);
            std::swprintf(b, 96, L"%.0f м", e.offRoute() ? e.routeOffset() : length(Vec2{n.x - car.x, n.z - car.z}));
            text(b, 22, {530, 30, 86, 36}, ink);
            text(e.offRoute() ? L"Назад на трассу" : wide(n.name), 16, {440, 84, 172, 26}, dim, StringAlignmentCenter);
        } else if (phase == Phase::Lights) {
            const int on = e.status().value("lights", 0);
            for (int i = 0; i < 5; ++i) {
                SolidBrush lamp(i < on ? red : Color(255, 45, 48, 54));
                g.FillEllipse(&lamp, 105 + i * 86, 26, 66, 66);
            }
        } else {
            const Staging& s = e.staging();
            text(wide(s.hint), 28, {18, 6, 584, 48}, phase == Phase::Staged ? green : ink, StringAlignmentCenter);
            const Gate& st = t.gates.front();
            if (s.distance > 25) {
                const Vec2 box = Vec2{st.x, st.z} - headingToDir(st.heading) * (RaceEngine::kBoxLength / 2);
                arrow(310, 86, bearing(box), amber);
            } else {
                // Offsets of the car from the ideal position in the box.
                std::swprintf(b, 96, L"вбок %+.1f м     до линии %.1f м     угол %+.0f°", s.lateral, -s.along, -s.headingError);
                text(b, 20, {18, 62, 584, 40}, s.inBox && s.straight ? green : amber, StringAlignmentCenter);
            }
        }
    }
    if (guiding) {
        g.FillRectangle(&panel, 0, 0, kWidth, 120);
        const double d = length(*target_ - Vec2{car.x, car.z});
        wchar_t b[64];
        if (d >= 1000) std::swprintf(b, 64, L"%.1f км", d / 1000); else std::swprintf(b, 64, L"%.0f м", d);
        arrow(80, 60, bearing(*target_), amber);
        text(wide(targetName_), 24, {150, 10, 452, 44}, dim);
        text(b, 42, {150, 50, 452, 60}, ink);
    }
    if (hasMessage) {
        SolidBrush msg(Color(235, 255, 190, 60));
        g.FillRectangle(&msg, 0, 126, kWidth, 60);
        text(message_, 26, {14, 126, kWidth - 28, 60}, Color(255, 15, 18, 22), StringAlignmentCenter);
    }

    if (!dump_.empty()) {
        static const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
        bmp.Save(dump_.c_str(), &png, nullptr);
        dump_.clear();
    }
    if (!show) return;

    POINT pos{(mi.rcMonitor.left + mi.rcMonitor.right - width) / 2, mi.rcMonitor.top + 24}, src{0, 0};
    SIZE size{width, height};
    HBITMAP hb = nullptr;
    bmp.GetHBITMAP(Color(0, 0, 0, 0), &hb);
    const HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
    const HGDIOBJ old = SelectObject(mem, hb);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd_, screen, &pos, &size, mem, &src, 0, &blend, ULW_ALPHA);
    SelectObject(mem, old); DeleteObject(hb); DeleteDC(mem); ReleaseDC(nullptr, screen);
    if (!visible_) { ShowWindow(hwnd_, SW_SHOWNOACTIVATE); visible_ = true; }
}
}
