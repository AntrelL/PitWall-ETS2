// Capture of one process on Windows. A copy of this program plays a tone far below what can be heard (-66 dB);
// it must be captured from that copy and must not come in from another process.
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <cmath>
#include <cstdio>
#include "game_sound.h"

using namespace pitwall;
namespace pitwall::game { unsigned long processId() { return 0; } }

static int play(double seconds) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* all = nullptr; IMMDevice* device = nullptr; IAudioClient* client = nullptr; IAudioRenderClient* out = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&all)))) return 3;
    if (FAILED(all->GetDefaultAudioEndpoint(eRender, eConsole, &device)) || FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&client)))) return 3;
    WAVEFORMATEX f{}; f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT; f.nChannels = 2; f.nSamplesPerSec = 48000; f.wBitsPerSample = 32; f.nBlockAlign = 8; f.nAvgBytesPerSec = 384000;
    UINT32 size = 0;
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0, &f, nullptr)) || FAILED(client->GetBufferSize(&size)) ||
        FAILED(client->GetService(__uuidof(IAudioRenderClient), reinterpret_cast<void**>(&out)))) return 3;
    client->Start();
    double at = 0;
    for (const ULONGLONG end = GetTickCount64() + ULONGLONG(seconds * 1000); GetTickCount64() < end; Sleep(10)) {
        UINT32 used = 0; client->GetCurrentPadding(&used);
        BYTE* b = nullptr;
        if (used == size || FAILED(out->GetBuffer(size - used, &b))) continue;
        float* s = reinterpret_cast<float*>(b);
        for (UINT32 i = 0; i < size - used; ++i, ++at) s[i * 2] = s[i * 2 + 1] = float(0.0005 * std::sin(at * 2 * 3.14159265358979 * 500 / 48000));
        out->ReleaseBuffer(size - used, 0);
    }
    client->Stop();
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 1 && argv[1][0] == 'p') return play(4);
    if (argc > 1) { Sleep(4000); return 0; }
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const auto copy = [&](const wchar_t* what) {
        std::wstring command = L"\"" + std::wstring(exe) + L"\" " + what;
        STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION p{};
        CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &p);
        return p;
    };
    // The silent one is a neighbour, not this program: a process is captured together with its children.
    const PROCESS_INFORMATION player = copy(L"play"), silent = copy(L"idle");
    if (!player.hProcess || !silent.hProcess) return 1;
    std::atomic<bool> stop{false};
    struct Heard { bool ok = false, works = false; size_t n = 0; double tone = 0; } player1, other;
    const auto listen = [&](DWORD process, Heard& h) {
        std::vector<int16_t> all;
        h.ok = captureProcess(process, stop, [&] { h.works = true; }, [&](const std::vector<int16_t>& s) { all.insert(all.end(), s.begin(), s.end()); });
        double re = 0, im = 0;                                         // how much of 500 Hz is there
        for (size_t i = 0; i < all.size(); ++i) { const double a = double(i) * 2 * 3.14159265358979 * 500 / kVoiceRate; re += all[i] * std::cos(a); im += all[i] * std::sin(a); }
        h.n = all.size(); h.tone = all.empty() ? 0 : 2 * std::hypot(re, im) / double(all.size()) / 32767;
    };
    Sleep(300);
    std::thread a(listen, player.dwProcessId, std::ref(player1)), b(listen, silent.dwProcessId, std::ref(other));
    Sleep(2000);
    DWORD code = STILL_ACTIVE; GetExitCodeProcess(player.hProcess, &code);
    if (code == 3) { stop = true; a.join(); b.join(); std::puts("no sound device, skipped"); return 0; }
    a.join();                                                          // ends by itself when the player does
    stop = true; b.join();
    std::printf("player: %d samples, tone %.6f; other process: %d samples, tone %.6f\n", int(player1.n), player1.tone, int(other.n), other.tone);
    const bool good = player1.ok && player1.works && player1.n > size_t(kVoiceRate) && player1.tone > 0.0002 && player1.tone < 0.0008 && other.ok && other.tone < 0.00003;
    std::puts(good ? "ok" : "FAILED");
    return !good;
}
