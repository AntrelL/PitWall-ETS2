// ets2-pitwall.dll — ETS2 telemetry plugin (Phase 2)
// Subscribes to SCS SDK channels, writes TelemetryData to shared memory every frame.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include <cstdio>

#include "scssdk.h"
#include "scssdk_value.h"
#include "scssdk_telemetry.h"
#include "scssdk_telemetry_truck_common_channels.h"
#include "telemetry_data.h"

// ── State ─────────────────────────────────────────────────────────────────────
// g_data is the working copy. Written only from the game's callback thread.
// Flushed to SHM at frame_end using a simple seqlock (odd counter = write in progress).
static TelemetryData    g_data;
static HANDLE           g_shm_handle = nullptr;
static TelemetryData*   g_shm_ptr    = nullptr;

// ── Shared memory ─────────────────────────────────────────────────────────────
static void shm_init() {
    g_shm_handle = CreateFileMappingA(
        INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
        0, static_cast<DWORD>(sizeof(TelemetryData)), PITWALL_SHM_NAME);
    if (!g_shm_handle) return;
    g_shm_ptr = static_cast<TelemetryData*>(
        MapViewOfFile(g_shm_handle, FILE_MAP_WRITE, 0, 0, sizeof(TelemetryData)));
    if (g_shm_ptr) {
        ZeroMemory(g_shm_ptr, sizeof(TelemetryData));
        g_shm_ptr->version = PITWALL_SHM_VERSION;
    }
}

static void shm_flush() {
    if (!g_shm_ptr) return;
    // Seqlock write: odd counter marks write in progress
    ++g_shm_ptr->write_counter;
    g_data.version      = PITWALL_SHM_VERSION;
    g_data.timestamp_ms = GetTickCount64();
    // Copy everything after write_counter (offset 8)
    memcpy(reinterpret_cast<char*>(g_shm_ptr)  + 8,
           reinterpret_cast<const char*>(&g_data) + 8,
           sizeof(TelemetryData) - 8);
    ++g_shm_ptr->write_counter;  // even = write done
}

static void shm_cleanup() {
    if (g_shm_ptr) { ZeroMemory(g_shm_ptr, sizeof(TelemetryData)); UnmapViewOfFile(g_shm_ptr); g_shm_ptr = nullptr; }
    if (g_shm_handle) { CloseHandle(g_shm_handle); g_shm_handle = nullptr; }
}

// ── Channel callbacks ─────────────────────────────────────────────────────────
// All callbacks run on the game's simulation thread — no locking needed.
// Indexed access: for per-wheel channels, `index` is the wheel slot.

#define CB_F(fn, fld) \
    static void __cdecl fn(const char*, scs_u32_t, const scs_value_t* v, scs_context_t) \
        { if (v) g_data.fld = v->value.float_value; }
#define CB_I(fn, fld) \
    static void __cdecl fn(const char*, scs_u32_t, const scs_value_t* v, scs_context_t) \
        { if (v) g_data.fld = v->value.s32_value; }
#define CB_B(fn, fld) \
    static void __cdecl fn(const char*, scs_u32_t, const scs_value_t* v, scs_context_t) \
        { if (v) g_data.fld = v->value.bool_value ? 1u : 0u; }

CB_F(cb_speed,        speed)
CB_F(cb_rpm,          rpm)
CB_I(cb_gear,         gear)
CB_I(cb_gear_dash,    gear_dash)
CB_F(cb_steer,        steer)
CB_F(cb_throttle,     throttle)
CB_F(cb_brake,        brake)
CB_F(cb_clutch,       clutch)
CB_B(cb_engine_on,    engine_on)
CB_B(cb_electric_on,  electric_on)
CB_F(cb_spd_limit,    spd_limit)
CB_F(cb_route_dist,   route_dist)
CB_F(cb_odometer,     odometer)
CB_B(cb_cruise_on,    cruise_on)
CB_F(cb_cruise_spd,   cruise_spd)
CB_F(cb_fuel,         fuel)
CB_F(cb_fuel_range,   fuel_range)
CB_F(cb_fuel_avg,     fuel_avg)
CB_B(cb_fuel_warn,    fuel_warn)
CB_F(cb_oil_pres,     oil_pres)
CB_B(cb_oil_warn,     oil_warn)
CB_F(cb_oil_temp,     oil_temp)
CB_F(cb_water_temp,   water_temp)
CB_B(cb_water_warn,   water_warn)
CB_F(cb_brake_temp,   brake_temp)
CB_F(cb_air_pres,     air_pres)
CB_B(cb_air_warn,     air_warn)
CB_B(cb_air_emerg,    air_emerg)
CB_F(cb_battery,      battery)
CB_B(cb_bat_warn,     bat_warn)
CB_B(cb_adblue_warn,  adblue_warn)
CB_F(cb_wear_engine,  wear_engine)
CB_F(cb_wear_trans,   wear_trans)
CB_F(cb_wear_cabin,   wear_cabin)
CB_F(cb_wear_chassis, wear_chassis)
CB_F(cb_wear_wheels,  wear_wheels)
CB_B(cb_park_brake,   park_brake)
CB_B(cb_motor_brake,  motor_brake)
CB_B(cb_diff_lock,    diff_lock)
CB_B(cb_lift_axle,    lift_axle)
CB_I(cb_retarder,     retarder)
CB_B(cb_lt_park,      lt_park)
CB_B(cb_lt_low,       lt_low)
CB_B(cb_lt_high,      lt_high)
CB_B(cb_lt_beacon,    lt_beacon)
CB_B(cb_lt_brake,     lt_brake)
CB_B(cb_lt_reverse,   lt_reverse)
CB_B(cb_wipers,       wipers)
CB_B(cb_blink_l,      blink_l)
CB_B(cb_blink_r,      blink_r)
CB_B(cb_hazard,       hazard)

#undef CB_F
#undef CB_I
#undef CB_B

static void __cdecl cb_wheel_susp(const char*, scs_u32_t idx, const scs_value_t* v, scs_context_t) {
    if (v && idx < PITWALL_MAX_WHEELS) g_data.wheels[idx].susp_defl = v->value.float_value;
}
static void __cdecl cb_wheel_vel(const char*, scs_u32_t idx, const scs_value_t* v, scs_context_t) {
    if (v && idx < PITWALL_MAX_WHEELS) g_data.wheels[idx].angular_vel = v->value.float_value;
}
static void __cdecl cb_wheel_ground(const char*, scs_u32_t idx, const scs_value_t* v, scs_context_t) {
    if (v && idx < PITWALL_MAX_WHEELS) g_data.wheels[idx].on_ground = v->value.bool_value ? 1u : 0u;
}

// ── Event callbacks ───────────────────────────────────────────────────────────
static void __cdecl cb_frame_end(scs_event_t, const void*, scs_context_t) {
    shm_flush();
}
static void __cdecl cb_paused(scs_event_t, const void*, scs_context_t) {
    g_data.sdk_active = 1; g_data.paused = 1;
}
static void __cdecl cb_started(scs_event_t, const void*, scs_context_t) {
    g_data.sdk_active = 1; g_data.paused = 0;
}

static void __cdecl cb_config(scs_event_t, const void* info, scs_context_t) {
    auto* cfg = static_cast<const scs_telemetry_configuration_t*>(info);
    if (!cfg || !cfg->id || !cfg->attributes) return;

    if (strcmp(cfg->id, "truck") == 0) {
        for (const scs_named_value_t* a = cfg->attributes; a->name; ++a) {
            if (!strcmp(a->name, SCS_TELEMETRY_TRUCK_ATTRIBUTE_fuel_capacity))
                g_data.fuel_cap = a->value.value.float_value;
            else if (!strcmp(a->name, SCS_TELEMETRY_TRUCK_ATTRIBUTE_rpm_limit))
                g_data.rpm_max = a->value.value.float_value;
            else if (!strcmp(a->name, SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_count))
                g_data.wheel_count = a->value.value.u32_value;
            else if (!strcmp(a->name, SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_radius) && a->index < PITWALL_MAX_WHEELS)
                g_data.wheels[a->index].radius = a->value.value.float_value;
            else if (!strcmp(a->name, SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_powered) && a->index < PITWALL_MAX_WHEELS)
                g_data.wheels[a->index].powered = a->value.value.bool_value ? 1u : 0u;
            else if (!strcmp(a->name, SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_simulated) && a->index < PITWALL_MAX_WHEELS)
                g_data.wheels[a->index].simulated = a->value.value.bool_value ? 1u : 0u;
        }
    } else if (strcmp(cfg->id, "job") == 0) {
        // Clear job fields on new config (may arrive with nullptr string to clear)
        g_data.cargo[0] = g_data.source_city[0] = g_data.dest_city[0] = '\0';
        g_data.cargo_mass = 0.f; g_data.planned_km = 0;

        for (const scs_named_value_t* a = cfg->attributes; a->name; ++a) {
            if (!strcmp(a->name, SCS_TELEMETRY_JOB_ATTRIBUTE_cargo)
                && a->value.type == SCS_VALUE_TYPE_string && a->value.value.string_value)
                strncpy_s(g_data.cargo, a->value.value.string_value, 63);
            else if (!strcmp(a->name, SCS_TELEMETRY_JOB_ATTRIBUTE_cargo_mass))
                g_data.cargo_mass = a->value.value.float_value;
            else if (!strcmp(a->name, SCS_TELEMETRY_JOB_ATTRIBUTE_destination_city)
                && a->value.type == SCS_VALUE_TYPE_string && a->value.value.string_value)
                strncpy_s(g_data.dest_city, a->value.value.string_value, 63);
            else if (!strcmp(a->name, SCS_TELEMETRY_JOB_ATTRIBUTE_source_city)
                && a->value.type == SCS_VALUE_TYPE_string && a->value.value.string_value)
                strncpy_s(g_data.source_city, a->value.value.string_value, 63);
            else if (!strcmp(a->name, SCS_TELEMETRY_JOB_ATTRIBUTE_planned_distance_km))
                g_data.planned_km = a->value.value.u32_value;
        }
    }
}

// ── SCS plugin entry points ───────────────────────────────────────────────────
extern "C" {

__declspec(dllexport)
scs_result_t __cdecl scs_telemetry_init(
    scs_u32_t   version,
    const void* params_raw)
{
    if (version < SCS_TELEMETRY_VERSION_1_00)
        return SCS_RESULT_unsupported;

    auto* p = static_cast<const scs_telemetry_init_params_t*>(params_raw);
    if (!p || !p->register_for_event || !p->register_for_channel)
        return SCS_RESULT_invalid_parameter;

    ZeroMemory(&g_data, sizeof(g_data));
    g_data.fuel_cap = 400.f;
    g_data.rpm_max  = 3500.f;

    shm_init();

    // ── Events ────────────────────────────────────────────────────────────────
    p->register_for_event(SCS_TELEMETRY_EVENT_frame_end,     cb_frame_end, nullptr);
    p->register_for_event(SCS_TELEMETRY_EVENT_paused,        cb_paused,    nullptr);
    p->register_for_event(SCS_TELEMETRY_EVENT_started,       cb_started,   nullptr);
    p->register_for_event(SCS_TELEMETRY_EVENT_configuration, cb_config,    nullptr);

    // ── Scalar channels ───────────────────────────────────────────────────────
#define REG(ch, type, cb) \
    p->register_for_channel(ch, SCS_U32_NIL, type, SCS_TELEMETRY_CHANNEL_FLAG_none, cb, nullptr)

    REG(SCS_TELEMETRY_TRUCK_CHANNEL_speed,                        SCS_VALUE_TYPE_float, cb_speed);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_engine_rpm,                   SCS_VALUE_TYPE_float, cb_rpm);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_engine_gear,                  SCS_VALUE_TYPE_s32,   cb_gear);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_displayed_gear,               SCS_VALUE_TYPE_s32,   cb_gear_dash);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_input_steer,                  SCS_VALUE_TYPE_float, cb_steer);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_input_throttle,               SCS_VALUE_TYPE_float, cb_throttle);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_input_brake,                  SCS_VALUE_TYPE_float, cb_brake);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_input_clutch,                 SCS_VALUE_TYPE_float, cb_clutch);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled,               SCS_VALUE_TYPE_bool,  cb_engine_on);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled,             SCS_VALUE_TYPE_bool,  cb_electric_on);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_speed_limit,       SCS_VALUE_TYPE_float, cb_spd_limit);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_distance,          SCS_VALUE_TYPE_float, cb_route_dist);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_odometer,                     SCS_VALUE_TYPE_float, cb_odometer);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_cruise_control,               SCS_VALUE_TYPE_bool,  cb_cruise_on);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_cruise_control_speed,         SCS_VALUE_TYPE_float, cb_cruise_spd);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_fuel,                         SCS_VALUE_TYPE_float, cb_fuel);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_fuel_range,                   SCS_VALUE_TYPE_float, cb_fuel_range);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_fuel_average_consumption,     SCS_VALUE_TYPE_float, cb_fuel_avg);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_fuel_warning,                 SCS_VALUE_TYPE_bool,  cb_fuel_warn);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_oil_pressure,                 SCS_VALUE_TYPE_float, cb_oil_pres);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_oil_pressure_warning,         SCS_VALUE_TYPE_bool,  cb_oil_warn);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_oil_temperature,              SCS_VALUE_TYPE_float, cb_oil_temp);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_water_temperature,            SCS_VALUE_TYPE_float, cb_water_temp);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_water_temperature_warning,    SCS_VALUE_TYPE_bool,  cb_water_warn);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_brake_temperature,            SCS_VALUE_TYPE_float, cb_brake_temp);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure,           SCS_VALUE_TYPE_float, cb_air_pres);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure_warning,   SCS_VALUE_TYPE_bool,  cb_air_warn);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure_emergency, SCS_VALUE_TYPE_bool,  cb_air_emerg);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_battery_voltage,              SCS_VALUE_TYPE_float, cb_battery);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_battery_voltage_warning,      SCS_VALUE_TYPE_bool,  cb_bat_warn);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_adblue_warning,               SCS_VALUE_TYPE_bool,  cb_adblue_warn);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_wear_engine,                  SCS_VALUE_TYPE_float, cb_wear_engine);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_wear_transmission,            SCS_VALUE_TYPE_float, cb_wear_trans);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_wear_cabin,                   SCS_VALUE_TYPE_float, cb_wear_cabin);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_wear_chassis,                 SCS_VALUE_TYPE_float, cb_wear_chassis);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_wear_wheels,                  SCS_VALUE_TYPE_float, cb_wear_wheels);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_parking_brake,                SCS_VALUE_TYPE_bool,  cb_park_brake);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_motor_brake,                  SCS_VALUE_TYPE_bool,  cb_motor_brake);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_differential_lock,            SCS_VALUE_TYPE_bool,  cb_diff_lock);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_lift_axle,                    SCS_VALUE_TYPE_bool,  cb_lift_axle);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_retarder_level,               SCS_VALUE_TYPE_s32,   cb_retarder);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_light_parking,                SCS_VALUE_TYPE_bool,  cb_lt_park);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_light_low_beam,               SCS_VALUE_TYPE_bool,  cb_lt_low);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_light_high_beam,              SCS_VALUE_TYPE_bool,  cb_lt_high);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_light_beacon,                 SCS_VALUE_TYPE_bool,  cb_lt_beacon);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_light_brake,                  SCS_VALUE_TYPE_bool,  cb_lt_brake);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_light_reverse,                SCS_VALUE_TYPE_bool,  cb_lt_reverse);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_wipers,                       SCS_VALUE_TYPE_bool,  cb_wipers);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_blinker_left,                 SCS_VALUE_TYPE_bool,  cb_blink_l);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_blinker_right,                SCS_VALUE_TYPE_bool,  cb_blink_r);
    REG(SCS_TELEMETRY_TRUCK_CHANNEL_hazard_warning,               SCS_VALUE_TYPE_bool,  cb_hazard);
#undef REG

    // ── Indexed wheel channels (0..PITWALL_MAX_WHEELS-1) ─────────────────────
    for (scs_u32_t i = 0; i < PITWALL_MAX_WHEELS; ++i) {
        p->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_susp_deflection, i,
            SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, cb_wheel_susp,  nullptr);
        p->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_velocity,        i,
            SCS_VALUE_TYPE_float, SCS_TELEMETRY_CHANNEL_FLAG_none, cb_wheel_vel,   nullptr);
        p->register_for_channel(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_on_ground,       i,
            SCS_VALUE_TYPE_bool,  SCS_TELEMETRY_CHANNEL_FLAG_none, cb_wheel_ground, nullptr);
    }

    return SCS_RESULT_ok;
}

__declspec(dllexport)
void __cdecl scs_telemetry_shutdown(void) {
    shm_cleanup();
}

} // extern "C"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_DETACH) shm_cleanup();
    return TRUE;
}
