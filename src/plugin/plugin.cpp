// ets2-pitwall.dll - SCS telemetry plugin. Runs inside the game process, therefore:
// callbacks only copy values, nothing blocks, nothing allocates, nothing throws.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>

#include "scssdk_telemetry.h"
#include "common/scssdk_telemetry_common_configs.h"
#include "common/scssdk_telemetry_common_channels.h"
#include "common/scssdk_telemetry_truck_common_channels.h"
#include "eurotrucks2/scssdk_eut2.h"
#include "telemetry_protocol.h"

using namespace pitwall;

namespace {

Snapshot     g_now{};             // working copy, touched only by the game thread
HANDLE       g_mapping = nullptr;
SharedBlock* g_block   = nullptr;
uint32_t     g_epoch   = 0;
uint64_t     g_lastTime = 0;
bool         g_newPhysicsFrame = false;
scs_value_fvector_t g_body{};     // velocity in vehicle space
bool         g_hasBody = false;
double       g_slipTime = 0;
float        g_slipHeading = 0;

// Invalid on Windows. The file is never truncated: the reader may have it mapped.
HANDLE wineFile() {
    char own[MAX_PATH];
    const DWORD forced = GetEnvironmentVariableA("PITWALL_SHARED_FILE", own, MAX_PATH);      // tests
    const auto open = [](const char* p) { return CreateFileA(p, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); };
    if (forced && forced < MAX_PATH) return open(own);
    if (!GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")) return INVALID_HANDLE_VALUE;
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const char*>(&wineFile), &self);
    const DWORD n = GetModuleFileNameA(self, own, MAX_PATH);
    char* name = n && n < MAX_PATH ? std::strrchr(own, '\\') : nullptr;
    if (name && size_t(name + 1 - own) + sizeof kPluginSideFile <= MAX_PATH) {
        std::memcpy(name + 1, kPluginSideFile, sizeof kPluginSideFile);
        if (const HANDLE f = open(own); f != INVALID_HANDLE_VALUE) return f;
    }
    return open(kWineFile);
}

bool openSharedMemory() {
    const HANDLE file = wineFile();
    g_mapping = CreateFileMappingA(file, nullptr, PAGE_READWRITE, 0, sizeof(SharedBlock), file == INVALID_HANDLE_VALUE ? kSharedMemoryName : nullptr);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);                                     // the mapping keeps it
    if (!g_mapping) return false;
    g_block = static_cast<SharedBlock*>(MapViewOfFile(g_mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedBlock)));
    if (!g_block) { CloseHandle(g_mapping); g_mapping = nullptr; return false; }
    // The block may survive a plugin reload while the panel keeps it open.
    g_block->magic = 0;
    g_block->ringCount.store(0);
    g_block->seq.store(0);
    g_block->version   = kProtocolVersion;
    g_block->blockSize = sizeof(SharedBlock);
    g_block->session   = GetTickCount64();
    std::atomic_thread_fence(std::memory_order_release);
    g_block->magic = kProtocolMagic;
    return true;
}

void closeSharedMemory() {
    if (g_block) { g_block->magic = 0; UnmapViewOfFile(g_block); g_block = nullptr; }
    if (g_mapping) { CloseHandle(g_mapping); g_mapping = nullptr; }
}

void publish() {
    if (!g_block) return;
    const float wear[] = {g_now.wearEngine, g_now.wearTransmission, g_now.wearCabin,
                          g_now.wearChassis, g_now.wearWheels};
    g_now.motion.damage = 0;
    for (float w : wear) if (w > g_now.motion.damage) g_now.motion.damage = w;
    if (g_newPhysicsFrame) {
        const double dt = g_now.motion.t - g_slipTime;
        float turn = g_now.motion.heading - g_slipHeading;                 // the heading wraps at 1
        turn -= turn > 0.5f ? 1.0f : turn < -0.5f ? -1.0f : 0.0f;
        const bool steady = dt > 0 && dt < 0.2;
        measureSlip(g_now, {g_hasBody ? -g_body.z : g_now.motion.speed, g_hasBody ? g_body.x : 0, steady ? float(turn * 6.283185307 / dt) : 0, steady ? float(dt) : 0});
        g_slipTime = g_now.motion.t; g_slipHeading = g_now.motion.heading;
    }
    g_now.motion.epoch = g_epoch;
    g_now.updatedMs = GetTickCount64();

    const uint32_t seq = g_block->seq.load(std::memory_order_relaxed);
    g_block->seq.store(seq + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    std::memcpy(&g_block->snapshot, &g_now, sizeof(Snapshot));
    g_block->seq.store(seq + 2, std::memory_order_release);

    if (g_newPhysicsFrame && g_now.hasPlacement && !g_now.paused) {
        const uint64_t n = g_block->ringCount.load(std::memory_order_relaxed);
        g_block->ring[n % kRingCapacity] = g_now.motion;
        g_block->ringCount.store(n + 1, std::memory_order_release);
    }
    g_newPhysicsFrame = false;
}

// ---- events -----------------------------------------------------------------

SCSAPI_VOID onFrameStart(const scs_event_t, const void* const info, const scs_context_t) {
    const auto* f = static_cast<const scs_telemetry_frame_start_t*>(info);
    const uint64_t t = f->paused_simulation_time;
    if ((f->flags & SCS_TELEMETRY_FRAME_START_FLAG_timer_restart) || t < g_lastTime) ++g_epoch;
    g_newPhysicsFrame = t != g_lastTime;
    g_lastTime = t;
    g_now.motion.t = static_cast<double>(t) * 1e-6;
}
SCSAPI_VOID onFrameEnd(const scs_event_t, const void* const, const scs_context_t) { publish(); }
SCSAPI_VOID onPause(const scs_event_t event, const void* const, const scs_context_t) {
    g_now.paused = event == SCS_TELEMETRY_EVENT_paused;
}

void copyString(char (&dst)[64], const char* src) {
    std::memset(dst, 0, sizeof dst);
    if (!src) return;
    size_t n = strnlen(src, sizeof dst - 1);
    // Do not cut a UTF-8 sequence in half.
    if (n == sizeof dst - 1) while (n && (static_cast<unsigned char>(src[n]) & 0xC0) == 0x80) --n;
    std::memcpy(dst, src, n);
}

SCSAPI_VOID onConfiguration(const scs_event_t, const void* const info, const scs_context_t) {
    const auto* cfg = static_cast<const scs_telemetry_configuration_t*>(info);
    if (std::strcmp(cfg->id, SCS_TELEMETRY_CONFIG_truck) != 0) return;
    g_now.wheelCount = 0;
    std::memset(g_now.wheels, 0, sizeof g_now.wheels);
    g_now.gearCount = 0; g_now.differentialRatio = 0; g_now.rpmLimit = 0; g_now.fuelCapacity = 0;
    std::memset(g_now.gearRatios, 0, sizeof g_now.gearRatios);
    g_now.vehicleBrand[0] = g_now.vehicleName[0] = g_now.vehicleId[0] = 0;      // no attributes: no vehicle
    for (const scs_named_value_t* a = cfg->attributes; a->name; ++a) {
        const auto is = [a](const char* name, scs_value_type_t type) {
            return a->value.type == type && std::strcmp(a->name, name) == 0;
        };
        const bool wheel = a->index != SCS_U32_NIL && a->index < kMaxWheels;
        if      (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_brand, SCS_VALUE_TYPE_string)) copyString(g_now.vehicleBrand, a->value.value_string.value);
        else if (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_name, SCS_VALUE_TYPE_string))  copyString(g_now.vehicleName, a->value.value_string.value);
        else if (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_id, SCS_VALUE_TYPE_string))    copyString(g_now.vehicleId, a->value.value_string.value);
        else if (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_fuel_capacity, SCS_VALUE_TYPE_float)) g_now.fuelCapacity = a->value.value_float.value;
        else if (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_rpm_limit, SCS_VALUE_TYPE_float))     g_now.rpmLimit = a->value.value_float.value;
        else if (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_count, SCS_VALUE_TYPE_u32))
            g_now.wheelCount = a->value.value_u32.value < kMaxWheels ? a->value.value_u32.value : kMaxWheels;
        else if (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_differential_ratio, SCS_VALUE_TYPE_float)) g_now.differentialRatio = a->value.value_float.value;
        else if (is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_forward_ratio, SCS_VALUE_TYPE_float) && a->index < kMaxGears) {
            g_now.gearRatios[a->index] = a->value.value_float.value;
            if (g_now.gearCount <= a->index) g_now.gearCount = a->index + 1;
        }
        else if (wheel && is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_radius, SCS_VALUE_TYPE_float))   g_now.wheels[a->index].radius = a->value.value_float.value;
        else if (wheel && is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_position, SCS_VALUE_TYPE_fvector)) { g_now.wheels[a->index].ahead = -a->value.value_fvector.z; g_now.wheels[a->index].side = a->value.value_fvector.x; }
        else if (wheel && is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_powered, SCS_VALUE_TYPE_bool))   g_now.wheels[a->index].powered = a->value.value_bool.value;
        else if (wheel && is(SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_steerable, SCS_VALUE_TYPE_bool)) g_now.wheels[a->index].steerable = a->value.value_bool.value;
    }
}

// ---- channels: the context points at the destination field ---------------------

SCSAPI_VOID storeFloat(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t ctx) {
    *static_cast<float*>(ctx) = v ? v->value_float.value : 0.0f;
}
SCSAPI_VOID storeBool(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t ctx) {
    *static_cast<uint8_t*>(ctx) = v && v->value_bool.value ? 1 : 0;
}
SCSAPI_VOID storeS32(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t ctx) {
    *static_cast<int32_t*>(ctx) = v ? v->value_s32.value : 0;
}
SCSAPI_VOID storeU32(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t ctx) {
    *static_cast<uint32_t*>(ctx) = v ? v->value_u32.value : 0;
}
SCSAPI_VOID storePlacement(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    if (!v) return;
    const auto& p = v->value_dplacement;
    g_now.motion.x = p.position.x;
    g_now.motion.y = p.position.y;
    g_now.motion.z = p.position.z;
    g_now.motion.heading = p.orientation.heading;
    g_now.motion.pitch   = p.orientation.pitch;
    g_now.motion.roll    = p.orientation.roll;
    g_now.hasPlacement = 1;
}
SCSAPI_VOID storeVelocity(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    if (!v) return;
    g_body = v->value_fvector; g_hasBody = true;
}
SCSAPI_VOID storeAcceleration(const scs_string_t, const scs_u32_t, const scs_value_t* const v, const scs_context_t) {
    if (!v) return;
    g_now.accelX = v->value_fvector.x;
    g_now.accelY = v->value_fvector.y;
    g_now.accelZ = v->value_fvector.z;
}

} // namespace

SCSAPI_RESULT scs_telemetry_init(const scs_u32_t version, const scs_telemetry_init_params_t* const params) {
    if (version != SCS_TELEMETRY_VERSION_1_00 && version != SCS_TELEMETRY_VERSION_1_01) return SCS_RESULT_unsupported;
    const auto* p = static_cast<const scs_telemetry_init_params_v100_t*>(params);

    std::memset(&g_now, 0, sizeof g_now);
    g_now.paused = 1;                    // the game starts paused and sends "started" later
    g_now.gameVersion = p->common.game_version;
    g_lastTime = 0;
    g_newPhysicsFrame = false;
    if (!openSharedMemory()) {
        p->common.log(SCS_LOG_TYPE_error, "[PitWall] cannot create shared memory");
        return SCS_RESULT_generic_error;
    }

    const bool eventsOk =
        p->register_for_event(SCS_TELEMETRY_EVENT_frame_start, onFrameStart, nullptr) == SCS_RESULT_ok &&
        p->register_for_event(SCS_TELEMETRY_EVENT_frame_end, onFrameEnd, nullptr) == SCS_RESULT_ok &&
        p->register_for_event(SCS_TELEMETRY_EVENT_paused, onPause, nullptr) == SCS_RESULT_ok &&
        p->register_for_event(SCS_TELEMETRY_EVENT_started, onPause, nullptr) == SCS_RESULT_ok &&
        p->register_for_event(SCS_TELEMETRY_EVENT_configuration, onConfiguration, nullptr) == SCS_RESULT_ok;
    if (!eventsOk) {
        p->common.log(SCS_LOG_TYPE_error, "[PitWall] cannot register for telemetry events");
        closeSharedMemory();
        return SCS_RESULT_generic_error;
    }

    // A missing channel must not disable the whole plugin: report it and go on.
    const auto channel = [p](const char* name, scs_u32_t index, scs_value_type_t type,
                             scs_telemetry_channel_callback_t cb, void* target) {
        // no_value: the callback also fires with NULL when the value disappears (no vehicle).
        if (p->register_for_channel(name, index, type, SCS_TELEMETRY_CHANNEL_FLAG_no_value, cb, target) != SCS_RESULT_ok
            && (index == SCS_U32_NIL || index == 0)) {
            char text[160] = "[PitWall] channel is not available: ";
            strncat(text, name, sizeof text - std::strlen(text) - 1);
            p->common.log(SCS_LOG_TYPE_warning, text);
        }
    };
    const auto f = [&](const char* n, float& d)    { channel(n, SCS_U32_NIL, SCS_VALUE_TYPE_float, storeFloat, &d); };
    const auto b = [&](const char* n, uint8_t& d)  { channel(n, SCS_U32_NIL, SCS_VALUE_TYPE_bool, storeBool, &d); };

    channel(SCS_TELEMETRY_TRUCK_CHANNEL_world_placement, SCS_U32_NIL, SCS_VALUE_TYPE_dplacement, storePlacement, nullptr);
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_local_linear_acceleration, SCS_U32_NIL, SCS_VALUE_TYPE_fvector, storeAcceleration, nullptr);
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_local_linear_velocity, SCS_U32_NIL, SCS_VALUE_TYPE_fvector, storeVelocity, nullptr);
    channel(SCS_TELEMETRY_TRUCK_CHANNEL_engine_gear, SCS_U32_NIL, SCS_VALUE_TYPE_s32, storeS32, &g_now.motion.gear);
    channel(SCS_TELEMETRY_CHANNEL_game_time, SCS_U32_NIL, SCS_VALUE_TYPE_u32, storeU32, &g_now.gameMinutes);

    f(SCS_TELEMETRY_TRUCK_CHANNEL_speed, g_now.motion.speed);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_engine_rpm, g_now.motion.rpm);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_effective_throttle, g_now.motion.throttle);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_effective_brake, g_now.motion.brake);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_effective_clutch, g_now.motion.clutch);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_effective_steering, g_now.motion.steer);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_fuel, g_now.motion.fuel);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_speed_limit, g_now.speedLimit);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_cruise_control, g_now.cruiseSpeed);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_distance, g_now.navDistance);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_navigation_time, g_now.navTime);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_odometer, g_now.odometer);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_fuel_range, g_now.fuelRange);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_fuel_average_consumption, g_now.fuelAverage);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_oil_pressure, g_now.oilPressure);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_oil_temperature, g_now.oilTemp);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_water_temperature, g_now.waterTemp);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_brake_temperature, g_now.brakeTemp);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure, g_now.airPressure);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_battery_voltage, g_now.battery);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_wear_engine, g_now.wearEngine);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_wear_transmission, g_now.wearTransmission);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_wear_cabin, g_now.wearCabin);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_wear_chassis, g_now.wearChassis);
    f(SCS_TELEMETRY_TRUCK_CHANNEL_wear_wheels, g_now.wearWheels);

    b(SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled, g_now.engineOn);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled, g_now.electricOn);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_parking_brake, g_now.parkingBrake);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_motor_brake, g_now.motorBrake);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_light_low_beam, g_now.lowBeam);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_light_high_beam, g_now.highBeam);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_light_brake, g_now.brakeLight);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_light_reverse, g_now.reverseLight);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_lblinker, g_now.leftBlinker);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_rblinker, g_now.rightBlinker);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_hazard_warning, g_now.hazard);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_wipers, g_now.wipers);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_fuel_warning, g_now.fuelWarning);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_oil_pressure_warning, g_now.oilWarning);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_water_temperature_warning, g_now.waterWarning);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure_warning, g_now.airWarning);
    b(SCS_TELEMETRY_TRUCK_CHANNEL_battery_voltage_warning, g_now.batteryWarning);

    for (scs_u32_t i = 0; i < kMaxWheels; ++i) {
        channel(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_susp_deflection, i, SCS_VALUE_TYPE_float, storeFloat, &g_now.wheels[i].suspension);
        channel(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_velocity, i, SCS_VALUE_TYPE_float, storeFloat, &g_now.wheels[i].angularVelocity);
        channel(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_on_ground, i, SCS_VALUE_TYPE_bool, storeBool, &g_now.wheels[i].onGround);
    }

    p->common.log(SCS_LOG_TYPE_message, "[PitWall] telemetry plugin ready");
    return SCS_RESULT_ok;
}

SCSAPI_VOID scs_telemetry_shutdown(void) { closeSharedMemory(); }

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_DETACH) closeSharedMemory();
    return TRUE;
}
