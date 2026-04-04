// ets2-pitwall.dll — ETS2 telemetry plugin stub
// Phase 2 will replace this with full SCS SDK integration.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Minimal SCS SDK type definitions (no external headers needed for stub)
typedef unsigned int scs_u32_t;
typedef int          scs_result_t;

#define SCS_RESULT_ok          ((scs_result_t)  0)
#define SCS_RESULT_unsupported ((scs_result_t) -1)
#define SCS_TELEMETRY_VERSION_1_00 0x00010000u

extern "C" {

__declspec(dllexport)
scs_result_t __cdecl scs_telemetry_init(
    const scs_u32_t version,
    const void* const /*params*/)
{
    if (version != SCS_TELEMETRY_VERSION_1_00) {
        return SCS_RESULT_unsupported;
    }
    return SCS_RESULT_ok;
}

__declspec(dllexport)
void __cdecl scs_telemetry_shutdown(void)
{
}

} // extern "C"

BOOL APIENTRY DllMain(HMODULE /*hModule*/, DWORD /*reason*/, LPVOID /*reserved*/)
{
    return TRUE;
}
