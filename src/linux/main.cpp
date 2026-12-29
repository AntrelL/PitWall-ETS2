// PitWall for Linux: the same core and interface as on Windows. The interface runs in a browser window of this computer.
#include "app.h"
#include "process.h"
#include "server.h"
#include "updater.h"
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace pitwall;

#define EMBED(name, file) __asm__(".section .rodata\n.global " #name "\n.global " #name "_end\n.balign 16\n" #name ":\n.incbin \"" file "\"\n" #name "_end:\n.byte 0\n.previous\n"); extern "C" const char name[], name##_end[];
EMBED(res_html, "index.html")
EMBED(res_css, "app.css")
EMBED(res_js, "app.bundle.js")
EMBED(res_phone, "phone.html")
EMBED(res_panel, "panel.js")
EMBED(res_plugin, "ets2-pitwall.dll")
EMBED(res_latin, "latin.woff2")
EMBED(res_latin_ext, "latin-ext.woff2")
EMBED(res_cyrillic, "cyrillic.woff2")
EMBED(res_numbers, "numbers.woff2")
#define RESOURCE(name) std::string(name, name##_end)

namespace {
volatile std::sig_atomic_t g_stop = 0;

// The interface is measured for Segoe UI, which Linux does not have. Open Sans is close in width and takes its name;
// a narrow cut of it stands in for Bahnschrift, the font of the big numbers.
std::string fonts() {
    static constexpr char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto face = [](const std::string& d, const char* range, const char* name = "'Segoe UI';font-weight:400 700") {
        std::string t = "@font-face{font-family:" + std::string(name) + ";font-display:block;unicode-range:" + std::string(range) + ";src:url(data:font/woff2;base64,";
        for (size_t i = 0; i < d.size(); i += 3) {
            const uint32_t v = uint32_t(uint8_t(d[i])) << 16 | (i + 1 < d.size() ? uint32_t(uint8_t(d[i + 1])) << 8 : 0) | (i + 2 < d.size() ? uint8_t(d[i + 2]) : 0);
            t += abc[v >> 18]; t += abc[v >> 12 & 63]; t += i + 1 < d.size() ? abc[v >> 6 & 63] : '='; t += i + 2 < d.size() ? abc[v & 63] : '=';
        }
        return t + ")}\n";
    };
    return face(RESOURCE(res_numbers), "U+0020-007E,U+00B7,U+2014,U+2212", "Bahnschrift;font-weight:600 700;font-stretch:82%") +
           face(RESOURCE(res_latin_ext), "U+0100-02BA,U+02BD-02C5,U+02C7-02CC,U+02CE-02D7,U+02DD-02FF,U+1E00-1E9F,U+1EF2-1EFF,U+20A0-20AB,U+20AD-20C4,U+2113") +
           face(RESOURCE(res_cyrillic), "U+0400-045F,U+0490-0491,U+04B0-04B1,U+2116") +
           face(RESOURCE(res_latin), "U+0000-00FF,U+0131,U+0152-0153,U+02BB-02BC,U+02C6,U+02DA,U+02DC,U+2000-206F,U+20AC,U+2122,U+2191,U+2193,U+2212,U+2215");
}

struct Options { fs::path data; bool demo = false, browser = true; std::string selftest, connect; };
struct Page { std::string name = "race"; bool main = false; };

fs::path dataFolder() {
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return fs::path(x) / "PitWall-ETS2";
    const char* h = std::getenv("HOME");
    return fs::path(h ? h : ".") / ".local/share/PitWall-ETS2";
}
std::string randomKey() {
    unsigned char b[16]; std::string s;
    if (getrandom(b, sizeof b, 0) != ssize_t(sizeof b)) throw std::runtime_error("No random numbers");
    for (const unsigned char c : b) { char t[3]; std::snprintf(t, 3, "%02x", c); s += t; }
    return s;
}

// Browsers on the engine of Firefox. "usual" is a part of the name of the .desktop file.
struct Gecko { const char* usual; std::vector<const char*> programs; const char* flatpak; };
const std::vector<Gecko> kGecko{{"zen", {"zen-browser", "zen"}, "app.zen_browser.zen"}, {"irefox", {"firefox", "firefox-esr"}, "org.mozilla.firefox"},
                                {"ibrewolf", {"librewolf"}, "io.gitlab.librewolf-community"}, {"loorp", {"floorp"}, "one.ablaze.floorp"}, {"aterfox", {"waterfox"}, "net.waterfox.waterfox"}};

// The program behind a .desktop file: an AppImage or an unpacked archive is known to the system only by it.
std::string desktopProgram(const std::string& name) {
    const char* home = std::getenv("HOME");
    const char* own = std::getenv("XDG_DATA_HOME");
    for (const fs::path& dir : {own && *own ? fs::path(own) : fs::path(home ? home : "") / ".local/share", fs::path("/usr/local/share"), fs::path("/usr/share")}) {
        const std::string text = readFile(dir / "applications" / name).value_or("");
        const size_t p = text.find("\nExec=");
        if (p == std::string::npos) continue;
        std::string line = text.substr(p + 6, text.find('\n', p + 6) - p - 6);
        line = line.starts_with('"') ? line.substr(1, line.find('"', 1) - 1) : line.substr(0, line.find(' '));
        if (!line.starts_with('/')) line = findProgram(line);
        return !line.empty() && !access(line.c_str(), X_OK) && !line.ends_with("/flatpak") && !line.ends_with("/env") ? line : "";
    }
    return "";
}

// A profile of its own: no tabs and no address bar, sound without a click, nothing shared with the driver's browsing.
bool openGecko(std::vector<std::string> command, const std::string& address, const fs::path& profile) {
    std::error_code ec; fs::create_directories(profile / "chrome", ec);
    writeFileAtomic(profile / "user.js", R"(user_pref("toolkit.legacyUserProfileCustomizations.stylesheets", true);
user_pref("browser.tabs.inTitlebar", 0);
user_pref("media.autoplay.default", 0);
user_pref("media.autoplay.blocking_policy", 0);
user_pref("dom.disable_open_during_load", false);
user_pref("dom.min_background_timeout_value", 50);
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.aboutwelcome.enabled", false);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("browser.sessionstore.resume_from_crash", false);
user_pref("browser.startup.page", 0);
user_pref("browser.warnOnQuit", false);
user_pref("full-screen-api.warning.timeout", 0);
user_pref("zen.welcome-screen.seen", true);
user_pref("zen.theme.content-element-separation", 0);
)");
    writeFileAtomic(profile / "chrome" / "userChrome.css", R"(#TabsToolbar, #nav-bar, #PersonalToolbar, #toolbar-menubar, #sidebar-main { visibility: collapse !important; }
/* Zen keeps its tabs in a column at the side. */
:root[zen-sidebar-expanded] #navigator-toolbox, #zen-sidebar-splitter, #zen-appcontent-navbar-wrapper, #zen-appcontent-navbar-container, .zen-browser-toolbar { display: none !important; }
.browserStack > browser { margin: 0 !important; }
)");
    for (const std::string& a : {std::string("--profile"), pathUtf8(profile), std::string("--new-window"), address}) command.push_back(a);
    return start(command) != 0;
}

// Any usual browser will do. The page opens as a window of its own, with the microphone and sound ready for the radio.
bool openBrowser(const std::string& address, const fs::path& data) {
    // The browser the user has chosen comes first.
    std::string usual = capture({"xdg-settings", "get", "default-web-browser"}).value_or("");
    while (!usual.empty() && usual.back() == '\n') usual.pop_back();
    const bool flatpak = !findProgram("flatpak").empty();
    const char* home = std::getenv("HOME");
    const auto gecko = [&](const Gecko& g, const std::string& known) {
        const fs::path profile = data / g.programs.front();
        if (!known.empty()) return openGecko({known}, address, profile);
        for (const char* f : g.programs) if (!findProgram(f).empty()) return openGecko({f}, address, profile);
        // Flatpak shows a program only its own folder in the home directory.
        return home && flatpak && capture({"flatpak", "info", g.flatpak}) && openGecko({"flatpak", "run", g.flatpak}, address, fs::path(home) / ".var/app" / g.flatpak / "pitwall");
    };
    for (const Gecko& g : kGecko) if (usual.find(g.usual) != std::string::npos && gecko(g, desktopProgram(usual))) return true;
    std::vector<std::string> command;
    for (const char* b : {"google-chrome-stable", "google-chrome", "chromium", "chromium-browser", "brave-browser", "brave", "microsoft-edge-stable", "microsoft-edge", "vivaldi-stable", "vivaldi", "opera"})
        if (command.empty() && !findProgram(b).empty()) command = {b};
    if (command.empty() && flatpak)
        for (const char* b : {"com.google.Chrome", "org.chromium.Chromium", "com.brave.Browser", "com.microsoft.Edge", "com.vivaldi.Vivaldi"})
            if (command.empty() && capture({"flatpak", "info", b})) command = {"flatpak", "run", "--filesystem=" + pathUtf8(data / "browser") + ":create", b};
    if (command.empty()) {
        for (const Gecko& g : kGecko) if (gecko(g, "")) return true;
        return start({"xdg-open", address}) != 0;
    }
    for (const std::string& a : {std::string("--app=") + address, "--user-data-dir=" + pathUtf8(data / "browser"), std::string("--no-first-run"), std::string("--no-default-browser-check"), std::string("--window-size=1440,900"),
                                 std::string("--autoplay-policy=no-user-gesture-required"), std::string("--disable-backgrounding-occluded-windows"), std::string("--disable-renderer-backgrounding"), std::string("--disable-background-timer-throttling")}) command.push_back(a);
    return start(command) != 0;
}
}

int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--demo") opt.demo = true;
        else if (a == "--no-browser") opt.browser = false;           // prints the address instead
        else if (a == "--selftest" && i + 1 < argc) { opt.selftest = argv[++i]; opt.demo = opt.selftest != "world"; }
        else if (a == "--connect" && i + 1 < argc) opt.connect = argv[++i];
        else if (a == "--data" && i + 1 < argc) opt.data = fs::absolute(argv[++i]);
        else if (a == "--wait" && i + 1 < argc) { const pid_t old = std::atoi(argv[++i]); for (int k = 0; k < 150 && old > 0 && !kill(old, 0); ++k) usleep(100000); }
        else if (a == "--version") { std::puts(PITWALL_VERSION); return 0; }
        else { std::fprintf(stderr, "PitWall %s\nOptions: --demo, --data FOLDER, --connect INVITATION, --no-browser, --version\n", PITWALL_VERSION); return 2; }
    }
    if (opt.data.empty()) opt.data = dataFolder();
    std::error_code ec; fs::create_directories(opt.data, ec);
    umask(077);
    std::signal(SIGPIPE, SIG_IGN);
    for (const int s : {SIGINT, SIGTERM, SIGHUP}) std::signal(s, [](int) { g_stop = 1; });
    Updater::cleanUp();

    // One copy for one data folder. The second start only opens a window of the first one.
    const int lock = open((opt.data / "lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    struct flock whole{}; whole.l_type = F_WRLCK;
    if (lock < 0) { std::fprintf(stderr, "No access to %s\n", opt.data.c_str()); return 1; }
    if (fcntl(lock, F_SETLK, &whole)) {
        const std::string address = readFile(opt.data / "address").value_or("");
        if (address.empty()) return 1;
        std::printf("PitWall is already running: %s\n", address.c_str());
        return !opt.browser || openBrowser(address, opt.data) ? 0 : 1;
    }

    try {
        const std::string key = randomKey();
        Server server(47810, key);
        std::map<int, Page> pages;
        std::unique_ptr<App> app;
        bool quit = false, seen = false;
        int code = 0;
        std::map<int, bool> open;
        auto before = std::chrono::steady_clock::now(), alone = before;
        const auto step = [&] {
            server.poll(5);
            const auto now = std::chrono::steady_clock::now();
            if (app && !quit) app->tick(std::chrono::duration<double>(now - before).count());
            before = now;
            while (waitpid(-1, nullptr, WNOHANG) > 0) {}
        };
        // The program goes on working while the dialog is open.
        const auto dialog = [&](const std::vector<std::vector<std::string>>& ways) -> fs::path {
            for (const auto& command : ways) {
                if (findProgram(command[0]).empty()) continue;
                int p[2]; if (pipe2(p, O_CLOEXEC)) return {};
                const pid_t pid = start(command, p[1]); ::close(p[1]); fcntl(p[0], F_SETFL, O_NONBLOCK);
                std::string out; char b[4096];
                for (; pid && !quit && !g_stop;) { const ssize_t n = read(p[0], b, sizeof b); if (n > 0) out.append(b, size_t(n)); else if (n == 0) break; else step(); }
                ::close(p[0]);
                while (!out.empty() && out.back() == '\n') out.pop_back();
                return out;
            }
            throw std::runtime_error("Для выбора файла нужна программа zenity или kdialog");
        };

        Host host;
        host.phonePage = [&] { std::string page = RESOURCE(res_phone); page.replace(page.find("/*PANEL*/"), 9, RESOURCE(res_panel)); return page; }();
        host.post = [&](int id, const std::string& t) { server.send(id, t); };
        host.window = [&](int id, const std::string& method, const Json& p) -> Json {
            if (method == "window.page") { pages[id].name = p.at("page"); return true; }
            if (method == "window.list") { Json w = Json::array(); for (const auto& [n, on] : open) w.push_back({{"id", n}, {"page", pages[n].name}, {"main", pages[n].main}}); return {{"windows", w}, {"monitors", Json::array()}}; }
            throw std::runtime_error("Неизвестный метод " + method);   // the rest is done by the page itself, see base.js
        };
        host.pickFolder = [&] { return dialog({{"zenity", "--file-selection", "--directory"}, {"kdialog", "--getexistingdirectory", "."}}); };
        host.pickFile = [&](const std::string& name, bool save) {
            return save ? dialog({{"zenity", "--file-selection", "--save", "--filename=" + name}, {"kdialog", "--getsavefilename", name}}) : dialog({{"zenity", "--file-selection"}, {"kdialog", "--getopenfilename", "."}});
        };
        host.capture = [](int, const std::string&, std::function<void(bool)> done) { done(true); };     // screenshots are made on Windows
        host.quit = [&](int c) { quit = true; code = c; };
        host.launch = [&](const fs::path& data, const std::string& invite) {
            const std::string self = fs::read_symlink("/proc/self/exe").string();
            if (!start({self, "--data", pathUtf8(data), "--connect", invite})) throw std::runtime_error("Не удалось запустить вторую копию программы");
        };
        app = std::make_unique<App>(host, opt.data, RESOURCE(res_plugin), opt.demo, opt.selftest, opt.connect);

        server.page = [&](int id, const std::map<std::string, std::string>& query) {
            const auto q = [&](const char* n) { const auto it = query.find(n); return it == query.end() ? std::string() : it->second; };
            Page& page = pages[id];
            page.main = q("main") == "1"; if (!q("page").empty()) page.name = q("page");
            std::string html = RESOURCE(res_html);
            const auto put = [&html](const std::string& mark, const std::string& text) { const size_t p = html.find(mark); if (p != std::string::npos) html.replace(p, mark.size(), text); };
            put("/*CSS*/", fonts() + RESOURCE(res_css));
            std::string boot = Json{{"id", id}, {"main", page.main}, {"page", page.name}, {"params", nullptr}, {"lang", app->english() ? "en" : "ru"}, {"os", "linux"}, {"key", key}}.dump(-1, ' ', true, Json::error_handler_t::replace);
            for (size_t p = 0; (p = boot.find('<', p)) != std::string::npos;) boot.replace(p, 1, "\\u003c");
            put("/*BOOT*/", "const BOOT=" + boot + ";");
            put("/*JS*/", RESOURCE(res_js));
            return html;
        };
        server.onOpen = [&](int id) {
            // The main window owns the radio, so there is only one: a new one replaces the old.
            if (pages[id].main) for (const auto& [n, on] : open) if (pages[n].main) server.close(n);
            open[id] = true; seen = true;
        };
        server.onClose = [&](int id) { open.erase(id); pages.erase(id); alone = std::chrono::steady_clock::now(); };
        server.onMessage = [&](int id, const std::string& t) { app->onMessage(id, t); };

        const std::string address = server.address("main=1");
        writeFileAtomic(opt.data / "address", address);
        std::printf("PitWall %s: %s\n", PITWALL_VERSION, address.c_str()); std::fflush(stdout);
        if (opt.browser && !openBrowser(address, opt.data)) std::fprintf(stderr, "No browser found. Open the address yourself.\n");
        while (!quit && !g_stop) {
            step();
            // All windows are closed: the program ends, as on Windows. A reload of the page takes much less time.
            if (seen && open.empty() && std::chrono::steady_clock::now() - alone > std::chrono::seconds(5)) break;
        }
        for (int i = 0; i < 20; ++i) server.poll(5);           // the last answers leave
        app.reset();
        fs::remove(opt.data / "address", ec);
        return code;
    } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; }
}
