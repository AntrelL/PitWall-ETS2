#include "updater.h"
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#else
#include "process.h"
#include <fstream>
#include <iterator>
#include <unistd.h>
#endif
#include <array>
#include <cstdio>
#include <optional>
#include <stdexcept>
#include <vector>
#include <json.hpp>
#include "files.h"

namespace pitwall {
namespace fs = std::filesystem;
using Json = nlohmann::json;

static constexpr const char* kRepo = "AntrelL/PitWall-ETS2";
#ifdef _WIN32
static constexpr const char* kAsset = "PitWall-ETS2.exe";
#else
static constexpr const char* kAsset = "PitWall-ETS2-linux";
#endif

bool isNewerVersion(const std::string& candidate, const std::string& current) {
    const auto parse = [](const std::string& s) { std::array<int, 3> v{}; std::sscanf(s.c_str(), "%d.%d.%d", &v[0], &v[1], &v[2]); return v; };
    return parse(candidate) > parse(current);
}

struct Response { int status = 0; std::string body; };      // status 0: no connection

#ifdef _WIN32
static std::wstring wide(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}

static Response get(const std::string& url) {
    struct Handle { HINTERNET h = nullptr; ~Handle() { if (h) WinHttpCloseHandle(h); } };
    const std::wstring w = wide(url);
    wchar_t host[256], path[4096];
    URL_COMPONENTS u{}; u.dwStructSize = sizeof u;
    u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 4096;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return {};
    Handle session{WinHttpOpen(L"PitWall-Updater", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)};
    if (!session.h) return {};
    WinHttpSetTimeouts(session.h, 10000, 10000, 15000, 30000);
    Handle connection{WinHttpConnect(session.h, host, u.nPort, 0)};
    if (!connection.h) return {};
    Handle request{WinHttpOpenRequest(connection.h, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)};
    if (!request.h || !WinHttpSendRequest(request.h, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(request.h, nullptr)) return {};
    Response r;
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
    std::vector<char> buffer(64 * 1024);
    for (DWORD n = 0;;) {
        if (!WinHttpReadData(request.h, buffer.data(), DWORD(buffer.size()), &n)) return {};
        if (!n) break;
        r.body.append(buffer.data(), n);
    }
    r.status = int(status);
    return r;
}

// Runs GitHub CLI without a window. It uses the account the user has signed in with; PitWall never sees the token.
static std::optional<std::string> github(const std::vector<std::string>& list) {
    std::wstring args;
    for (const std::string& a : list) args += L"\"" + wide(a) + L"\" ";
    wchar_t exe[MAX_PATH];
    if (!SearchPathW(nullptr, L"gh.exe", nullptr, MAX_PATH, exe, nullptr)) return std::nullopt;
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE read = nullptr, write = nullptr;
    if (!CreatePipe(&read, &write, &sa, 0)) return std::nullopt;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    const HANDLE null = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = write; si.hStdError = null; si.hStdInput = null;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" " + args;
    const bool started = CreateProcessW(exe, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(write); CloseHandle(null);
    std::string out;
    DWORD code = 1;
    if (started) {
        char b[8192];
        for (DWORD n = 0; ReadFile(read, b, sizeof b, &n, nullptr) && n;) out.append(b, n);
        WaitForSingleObject(pi.hProcess, 60000);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    }
    CloseHandle(read);
    return code == 0 ? std::optional(out) : std::nullopt;
}

static std::string sha256(const fs::path& file) {
    const std::string data = readFile(file).value_or("");
    std::array<unsigned char, 32> d{};
    BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())), ULONG(data.size()), d.data(), ULONG(d.size()));
    std::string hex;
    for (const unsigned char c : d) { char b[3]; std::snprintf(b, 3, "%02x", c); hex += b; }
    return hex;
}

#else
// curl and sha256sum are part of every desktop distribution; the program itself stays one static file.
static Response get(const std::string& url) {
    const auto out = capture({"curl", "-sSL", "--proto", "=https", "--proto-redir", "=https", "--connect-timeout", "10", "--max-time", "300", "-A", "PitWall-Updater", "-w", "\n%{http_code}", url});
    if (!out) return {};
    const size_t e = out->rfind('\n');
    return e == std::string::npos ? Response{} : Response{std::atoi(out->c_str() + e + 1), out->substr(0, e)};
}
static std::optional<std::string> github(std::vector<std::string> args) { args.insert(args.begin(), "gh"); return capture(args); }
static std::string sha256(const fs::path& file) { return capture({"sha256sum", "-b", file.string()}).value_or("").substr(0, 64); }
#endif

void Updater::run(void (Updater::*job)()) {
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this, job] {
        try { (this->*job)(); }
        catch (const std::exception& e) { State s = state(); s.status = Status::Failed; s.error = e.what(); set(s); }
    });
}

void Updater::check() { if (busy() || state().status == Status::Ready) return; set({Status::Checking, "", "", ""}); run(&Updater::doCheck); }
void Updater::download() {
    State s = state();
    if (busy() || s.version.empty()) return;
    s.status = Status::Downloading; s.error.clear(); set(s);
    run(&Updater::doDownload);
}

void Updater::doCheck() {
    const std::string api = std::string("repos/") + kRepo + "/releases/latest";
    Response r = get("https://api.github.com/" + api);
    if (!r.status) throw std::runtime_error("Нет связи с GitHub");
    viaCli_ = r.status != 200;
    if (viaCli_) {                                          // a private repository, or the anonymous limit is used up
        const auto text = github({"api", api});
        if (!text) throw std::runtime_error("Не удалось получить список версий с GitHub. Попробуйте позже");
        r.body = *text;
    }
    const Json j = Json::parse(r.body, nullptr, false);
    if (!j.is_object() || !j.contains("tag_name")) throw std::runtime_error("Неожиданный ответ GitHub");
    std::string version = j.at("tag_name");
    if (version.starts_with("v")) version.erase(0, 1);
    if (!isNewerVersion(version, PITWALL_VERSION)) { set({Status::UpToDate, "", "", ""}); return; }
    url_.clear(); sha256_.clear();
    for (const Json& a : j.at("assets")) if (a.value("name", "") == kAsset) {
        url_ = a.value("browser_download_url", "");
        if (a.contains("digest") && a["digest"].is_string()) sha256_ = a["digest"].get<std::string>();
    }
    if (url_.empty() || !sha256_.starts_with("sha256:")) throw std::runtime_error("В выпуске " + version + " нет файла программы");
    sha256_.erase(0, 7);
    set({Status::Available, version, j.contains("body") && j["body"].is_string() ? j["body"].get<std::string>() : "", ""});
}

void Updater::doDownload() {
    State s = state();
    const fs::path file = dir_ / kAsset;
    std::error_code ec; fs::create_directories(dir_, ec); fs::remove(file, ec);
    if (viaCli_) {
        if (!github({"release", "download", "v" + s.version, "-R", kRepo, "-p", kAsset, "-D", pathUtf8(dir_), "--clobber"}))
            throw std::runtime_error("Не удалось загрузить обновление");
    } else {
        const Response r = get(url_);
        if (r.status != 200) throw std::runtime_error("Не удалось загрузить обновление");
        if (!writeFileAtomic(file, r.body)) throw std::runtime_error("Не удалось записать обновление на диск");
    }
    if (sha256(file) != sha256_) { fs::remove(file, ec); throw std::runtime_error("Файл обновления повреждён, попробуйте ещё раз"); }
    s.status = Status::Ready;
    set(s);
}

#ifdef _WIN32
static fs::path self() { wchar_t b[32768]; return {std::wstring(b, GetModuleFileNameW(nullptr, b, 32768))}; }
static fs::path retired() { fs::path p = self(); p += L".old"; return p; }

void Updater::replaceAndRestart() {
    if (state().status != Status::Ready) throw std::runtime_error("Обновление ещё не загружено");
    const fs::path exe = self(), old = retired(), fresh = dir_ / kAsset;
    // Windows lets a running exe be renamed, but not overwritten.
    DeleteFileW(old.c_str());
    if (!MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) throw std::runtime_error("Нет прав на замену файла программы. Переместите её в другую папку");
    std::wstring cmd = GetCommandLineW();
    if (const size_t p = cmd.find(L" --wait "); p != std::wstring::npos) cmd.erase(p);
    cmd += L" --wait " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{}; si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!MoveFileExW(fresh.c_str(), exe.c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH) ||
        !CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);          // the old version keeps working
        throw std::runtime_error("Не удалось заменить файл программы, осталась прежняя версия");
    }
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
}

void Updater::cleanUp() { DeleteFileW(retired().c_str()); }
#else
void Updater::replaceAndRestart() {
    if (state().status != Status::Ready) throw std::runtime_error("Обновление ещё не загружено");
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe"), fresh = dir_ / kAsset;
    fs::path next = exe; next += ".new";
    // Copied next to the program first: a rename inside one folder cannot stop half-way.
    fs::copy_file(fresh, next, fs::copy_options::overwrite_existing, ec);
    if (!ec) fs::permissions(next, fs::perms(0755), ec);
    if (!ec) fs::rename(next, exe, ec);
    if (ec) { std::error_code x; fs::remove(next, x); throw std::runtime_error("Нет прав на замену файла программы. Переместите её в другую папку"); }
    fs::remove(fresh, ec);
    std::ifstream f("/proc/self/cmdline", std::ios::binary);
    const std::string line{std::istreambuf_iterator<char>(f), {}};
    std::vector<std::string> args{exe.string()};
    for (size_t p = line.find('\0'); p != std::string::npos && p + 1 < line.size(); p = line.find('\0', p + 1)) args.push_back(line.c_str() + p + 1);
    for (size_t i = 1; i + 1 < args.size(); ++i) if (args[i] == "--wait") { args.erase(args.begin() + std::ptrdiff_t(i), args.begin() + std::ptrdiff_t(i) + 2); break; }
    args.push_back("--wait"); args.push_back(std::to_string(getpid()));
    if (!start(args)) throw std::runtime_error("Обновление установлено. Запустите программу ещё раз");
}
void Updater::cleanUp() {}
#endif
}
