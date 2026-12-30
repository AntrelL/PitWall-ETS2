// Sound of one process: "process loopback" of Windows 10 2004 and newer. On older ones it fails and the radio makes the noise itself.
#define NOMINMAX
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include "game.h"
#include "game_sound.h"

namespace pitwall {
namespace {
// From audioclientactivationparams.h, which the headers of the compiler do not have.
struct LoopbackParams { int type; DWORD process; int mode; };            // type 1: process loopback, mode 0: the process and its children
constexpr wchar_t kLoopbackDevice[] = L"VAD\\Process_Loopback";
using Activate = HRESULT(STDAPICALLTYPE*)(LPCWSTR, REFIID, PROPVARIANT*, IActivateAudioInterfaceCompletionHandler*, IActivateAudioInterfaceAsyncOperation**);

// Called on a thread of the system. IAgileObject has no methods, it only says that this is fine.
struct Done final : IActivateAudioInterfaceCompletionHandler {
    std::atomic<ULONG> refs{1};
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Done() { CloseHandle(event); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        static constexpr GUID agile{0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
        if (id != __uuidof(IUnknown) && id != agile && id != __uuidof(IActivateAudioInterfaceCompletionHandler)) { *out = nullptr; return E_NOINTERFACE; }
        *out = this; AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const ULONG n = --refs; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation*) override { SetEvent(event); return S_OK; }
};

IAudioClient* loopback(DWORD process) {
    static const auto activate = reinterpret_cast<Activate>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"mmdevapi.dll"), "ActivateAudioInterfaceAsync")));
    if (!activate) return nullptr;
    LoopbackParams params{1, process, 0};
    PROPVARIANT v{};
    v.vt = VT_BLOB; v.blob.cbSize = sizeof params; v.blob.pBlobData = reinterpret_cast<BYTE*>(&params);
    IAudioClient* client = nullptr;
    IActivateAudioInterfaceAsyncOperation* op = nullptr;
    Done* done = new Done;
    if (SUCCEEDED(activate(kLoopbackDevice, __uuidof(IAudioClient), &v, done, &op)) && WaitForSingleObject(done->event, 5000) == WAIT_OBJECT_0) {
        HRESULT hr = E_FAIL; IUnknown* got = nullptr;
        if (SUCCEEDED(op->GetActivateResult(&hr, &got)) && SUCCEEDED(hr) && got) got->QueryInterface(__uuidof(IAudioClient), reinterpret_cast<void**>(&client));
        if (got) got->Release();
    }
    if (op) op->Release();
    done->Release();
    return client;
}
}

bool captureProcess(unsigned long process, const std::atomic<bool>& stop, const std::function<void()>& heard, const SoundSink& sink) {
    const HANDLE game = OpenProcess(SYNCHRONIZE, FALSE, process);
    if (!game) return false;
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    bool ok = false;
    if (IAudioClient* client = loopback(process)) {
        WAVEFORMATEX f{};
        f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT; f.nChannels = 2; f.nSamplesPerSec = kVoiceRate * Decimator::kFactor; f.wBitsPerSample = 32;
        f.nBlockAlign = 8; f.nAvgBytesPerSec = f.nSamplesPerSec * 8;
        const HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        IAudioCaptureClient* in = nullptr;
        if (SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 200000, 0, &f, nullptr)) &&
            SUCCEEDED(client->SetEventHandle(ready)) && SUCCEEDED(client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&in))) && SUCCEEDED(client->Start())) {
            ok = true; heard();
            Decimator down; std::vector<float> mono; std::vector<int16_t> out;
            bool alive = true;
            while (alive && !stop && WaitForSingleObject(game, 0) == WAIT_TIMEOUT) {
                WaitForSingleObject(ready, 100);
                UINT32 n = 0;
                for (HRESULT hr = in->GetNextPacketSize(&n); ; hr = in->GetNextPacketSize(&n)) {
                    if (FAILED(hr)) { alive = false; break; }                // the sound device is gone: the caller begins again
                    if (!n) break;
                    BYTE* data = nullptr; DWORD flags = 0;
                    if (FAILED(in->GetBuffer(&data, &n, &flags, nullptr, nullptr))) { alive = false; break; }
                    mono.assign(n, 0);
                    if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) { const float* s = reinterpret_cast<const float*>(data); for (UINT32 i = 0; i < n; ++i) mono[i] = (s[i * 2] + s[i * 2 + 1]) / 2; }
                    in->ReleaseBuffer(n);
                    down.add(mono.data(), n, out);
                }
                if (!out.empty()) { sink(out); out.clear(); }
            }
            client->Stop();
        }
        if (in) in->Release();
        client->Release();
        CloseHandle(ready);
    }
    if (com) CoUninitialize();
    CloseHandle(game);
    return ok;
}

bool captureGame(const std::atomic<bool>& stop, const std::function<void()>& heard, const SoundSink& sink) {
    const unsigned long p = game::processId();
    return p && captureProcess(p, stop, heard, sink);
}
}
