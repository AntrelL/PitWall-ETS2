#pragma once
#include "scssdk.h"
#include "scssdk_value.h"

#define SCS_TELEMETRY_VERSION_1_00 0x00010000u
#define SCS_TELEMETRY_VERSION_1_01 0x00010001u

// ── Events ────────────────────────────────────────────────────────────────────
typedef unsigned int scs_event_t;
#define SCS_TELEMETRY_EVENT_invalid        ((scs_event_t)0)
#define SCS_TELEMETRY_EVENT_frame_start    ((scs_event_t)1)
#define SCS_TELEMETRY_EVENT_frame_end      ((scs_event_t)2)
#define SCS_TELEMETRY_EVENT_paused         ((scs_event_t)3)
#define SCS_TELEMETRY_EVENT_started        ((scs_event_t)4)
#define SCS_TELEMETRY_EVENT_configuration  ((scs_event_t)5)

// ── Channel flags ─────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_CHANNEL_FLAG_none        0x00000000u
#define SCS_TELEMETRY_CHANNEL_FLAG_each_frame  0x00000001u
#define SCS_TELEMETRY_CHANNEL_FLAG_no_current  0x00000002u

// ── Configuration event payload ───────────────────────────────────────────────
// Delivered when a truck/job/substance config is loaded or cleared.
struct scs_telemetry_configuration_t {
    const char*              id;         // "truck", "job", "substance", ...
    const scs_named_value_t* attributes; // NULL-terminated array
};

// ── Callbacks ─────────────────────────────────────────────────────────────────
typedef void(__cdecl *scs_telemetry_event_callback_t)(
    scs_event_t   event,
    const void*   event_info,
    scs_context_t context);

typedef void(__cdecl *scs_telemetry_channel_callback_t)(
    const char*        name,
    scs_u32_t          index,
    const scs_value_t* value,
    scs_context_t      context);

// ── Init params (v1.00 prefix layout) ────────────────────────────────────────
// v1.01 appends additional fields after unregister_from_channel.
// We only read the v1.00 fields — safe because structs grow at the end.
struct scs_telemetry_init_params_t {
    scs_u32_t   game_version;   // SCS_TELEMETRY_VERSION_*
    scs_u32_t   _pad0;
    const char* game_id;        // e.g. "eut2"
    const char* game_name;      // e.g. "Euro Truck Simulator 2"
    scs_log_t   log;

    scs_result_t (__cdecl *register_for_event)(
        scs_event_t                     event,
        scs_telemetry_event_callback_t  callback,
        scs_context_t                   context);

    scs_result_t (__cdecl *register_for_channel)(
        const char*                      name,
        scs_u32_t                        index,
        scs_value_type_t                 type,
        scs_u32_t                        flags,
        scs_telemetry_channel_callback_t callback,
        scs_context_t                    context);

    scs_result_t (__cdecl *unregister_from_channel)(
        const char*                      name,
        scs_u32_t                        index,
        scs_value_type_t                 type,
        scs_telemetry_channel_callback_t callback);
};
