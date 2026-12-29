// Loads the real plugin DLL the way the game does and checks what comes out of shared memory.
#define NOMINMAX
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "scssdk_telemetry.h"
#include "common/scssdk_telemetry_common_configs.h"
#include "common/scssdk_telemetry_truck_common_channels.h"
#include "telemetry_source.h"

using namespace pitwall;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { ++failures; std::printf("FAIL %d  %s\n", __LINE__, #c); } } while (0)

struct Chan { scs_telemetry_channel_callback_t cb; scs_context_t ctx; scs_value_type_t type; };
static std::map<std::string, Chan> channels;
static std::map<scs_event_t, scs_telemetry_event_callback_t> events;

SCSAPI_VOID gameLog(const scs_log_type_t, const scs_string_t m) { std::printf("  log: %s\n", m); }
SCSAPI_RESULT regEvent(const scs_event_t e, const scs_telemetry_event_callback_t cb, const scs_context_t) { events[e] = cb; return SCS_RESULT_ok; }
SCSAPI_RESULT unregEvent(const scs_event_t) { ++failures; return SCS_RESULT_ok; }
SCSAPI_RESULT regChannel(const scs_string_t n, const scs_u32_t i, const scs_value_type_t t, const scs_u32_t, const scs_telemetry_channel_callback_t cb, const scs_context_t c) {
    channels[std::string(n) + (i == SCS_U32_NIL ? "" : "#" + std::to_string(i))] = {cb, c, t}; return SCS_RESULT_ok;
}
SCSAPI_RESULT unregChannel(const scs_string_t, const scs_u32_t, const scs_value_type_t) { return SCS_RESULT_ok; }

static void send(const char* name, scs_value_t v) { const auto it = channels.find(name); CHECK(it != channels.end() && it->second.type == v.type); if (it != channels.end()) it->second.cb(name, SCS_U32_NIL, &v, it->second.ctx); }
static void sendF(const char* name, float x) { scs_value_t v{}; v.type = SCS_VALUE_TYPE_float; v.value_float.value = x; send(name, v); }

int main(int argc, char** argv) {
    HMODULE dll = LoadLibraryA(argv[1]);
    if (!dll) { std::printf("cannot load %s\n", argv[1]); return 1; }
    const auto init = reinterpret_cast<decltype(&scs_telemetry_init)>(reinterpret_cast<void*>(GetProcAddress(dll, "scs_telemetry_init")));
    const auto shutdown = reinterpret_cast<decltype(&scs_telemetry_shutdown)>(reinterpret_cast<void*>(GetProcAddress(dll, "scs_telemetry_shutdown")));
    CHECK(init && shutdown); if (failures) return 1;

    scs_telemetry_init_params_v101_t p{};
    p.common.game_name = "Euro Truck Simulator 2"; p.common.game_id = "eut2"; p.common.game_version = SCS_MAKE_VERSION(1, 18); p.common.log = gameLog;
    p.register_for_event = regEvent; p.unregister_from_event = unregEvent; p.register_for_channel = regChannel; p.unregister_from_channel = unregChannel;
    CHECK(init(SCS_TELEMETRY_VERSION_1_01, &p) == SCS_RESULT_ok);
    CHECK(events.size() == 5 && channels.size() > 80);

    ShmSource source;
    std::vector<MotionSample> samples; Snapshot snap{};
    CHECK(source.poll(samples, snap) == Connection::Waiting);

    scs_named_value_t a[9] = {};
    a[0].name = SCS_TELEMETRY_CONFIG_ATTRIBUTE_name; a[0].index = SCS_U32_NIL; a[0].value.type = SCS_VALUE_TYPE_string; a[0].value.value_string.value = "Кавычка \" GT";
    a[1].name = SCS_TELEMETRY_CONFIG_ATTRIBUTE_rpm_limit; a[1].index = SCS_U32_NIL; a[1].value.type = SCS_VALUE_TYPE_float; a[1].value.value_float.value = 7000;
    a[2].name = SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_radius; a[2].index = 3; a[2].value.type = SCS_VALUE_TYPE_float; a[2].value.value_float.value = 0.35f;
    a[3].name = SCS_TELEMETRY_CONFIG_ATTRIBUTE_wheel_count; a[3].index = SCS_U32_NIL; a[3].value.type = SCS_VALUE_TYPE_u32; a[3].value.value_u32.value = 4;
    for (int i = 0; i < 2; ++i) { a[4 + i].name = SCS_TELEMETRY_CONFIG_ATTRIBUTE_forward_ratio; a[4 + i].index = scs_u32_t(i); a[4 + i].value.type = SCS_VALUE_TYPE_float; a[4 + i].value.value_float.value = 3.0f - float(i); }
    a[6].name = SCS_TELEMETRY_CONFIG_ATTRIBUTE_differential_ratio; a[6].index = SCS_U32_NIL; a[6].value.type = SCS_VALUE_TYPE_float; a[6].value.value_float.value = 3.55f;
    a[7].name = SCS_TELEMETRY_CONFIG_ATTRIBUTE_id; a[7].index = SCS_U32_NIL; a[7].value.type = SCS_VALUE_TYPE_string; a[7].value.value_string.value = "vehicle.gt";
    scs_telemetry_configuration_t cfg{SCS_TELEMETRY_CONFIG_truck, a};
    events[SCS_TELEMETRY_EVENT_configuration](SCS_TELEMETRY_EVENT_configuration, &cfg, nullptr);
    events[SCS_TELEMETRY_EVENT_started](SCS_TELEMETRY_EVENT_started, nullptr, nullptr);

    const auto frame = [&](uint64_t us, double x, uint32_t flags = 0) {
        scs_telemetry_frame_start_t f{}; f.flags = flags; f.paused_simulation_time = us;
        events[SCS_TELEMETRY_EVENT_frame_start](SCS_TELEMETRY_EVENT_frame_start, &f, nullptr);
        scs_value_t v{}; v.type = SCS_VALUE_TYPE_dplacement; v.value_dplacement.position = {x, 5, -7}; v.value_dplacement.orientation = {0.25f, 0, 0};
        send(SCS_TELEMETRY_TRUCK_CHANNEL_world_placement, v);
        sendF(SCS_TELEMETRY_TRUCK_CHANNEL_speed, 42);
        sendF(SCS_TELEMETRY_TRUCK_CHANNEL_fuel, 33);
        // Wheel 3 turns twice as fast as the car moves: slip 0.5. The others are in the air.
        sendF((std::string(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_velocity) + "#3").c_str(), float(84 / (2 * 3.14159265 * 0.35)));
        scs_value_t on{}; on.type = SCS_VALUE_TYPE_bool; on.value_bool.value = 1; send((std::string(SCS_TELEMETRY_TRUCK_CHANNEL_wheel_on_ground) + "#3").c_str(), on);
        events[SCS_TELEMETRY_EVENT_frame_end](SCS_TELEMETRY_EVENT_frame_end, nullptr, nullptr);
    };
    // For the check under Wine: drives north at 60 m/s in real time, so another program can watch.
    if (argc > 3 && !std::strcmp(argv[2], "--drive")) { for (int i = 1, n = std::atoi(argv[3]) * 60; i <= n; ++i) { frame(i * 16667ull, i); Sleep(16); } std::exit(0); }
    for (int i = 1; i <= 100; ++i) frame(i * 16667ull, i);
    frame(100 * 16667ull, 100);                         // same physics time: no duplicate sample
    CHECK(source.poll(samples, snap) == Connection::Live);
    CHECK(samples.size() == 100);
    if (samples.size() == 100) { CHECK(samples[41].x == 42 && samples[41].z == -7 && samples[41].speed == 42 && samples[41].fuel == 33); CHECK(std::abs(samples[59].t - 1.00002) < 1e-6); }
    CHECK(snap.rpmLimit == 7000 && snap.wheels[3].radius == 0.35f && snap.gearCount == 2 && snap.gearRatios[1] == 2.0f && snap.differentialRatio == 3.55f && std::string(snap.vehicleId) == "vehicle.gt" && std::abs(snap.motion.slip - 0.5f) < 0.01f && std::strcmp(snap.vehicleName, "Кавычка \" GT") == 0);

    samples.clear(); source.poll(samples, snap); CHECK(samples.empty());
    for (int i = 1; i <= 5000; ++i) frame(i * 16667ull, i, i == 1 ? 1 : 0);   // ring overrun
    source.poll(samples, snap);
    CHECK(samples.size() > 3000 && samples.size() < kRingCapacity && samples.back().x == 5000 && samples.back().epoch == 1);

    events[SCS_TELEMETRY_EVENT_paused](SCS_TELEMETRY_EVENT_paused, nullptr, nullptr);
    frame(5001 * 16667ull, 1); samples.clear();
    CHECK(source.poll(samples, snap) == Connection::Paused && samples.empty());
    shutdown();
    CHECK(source.poll(samples, snap) == Connection::Offline);
    CHECK(init(SCS_TELEMETRY_VERSION_1_01, &p) == SCS_RESULT_ok);              // "sdk reinit" in the console
    frame(1, 1); CHECK(source.poll(samples, snap) != Connection::Offline);
    shutdown(); FreeLibrary(dll);
    std::printf("plugin: %d failed\n", failures);
    return failures != 0;
}
