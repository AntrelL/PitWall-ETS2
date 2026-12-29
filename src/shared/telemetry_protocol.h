#pragma once
// Shared-memory contract between ets2-pitwall.dll (writer, inside the game) and
// PitWall-ETS2.exe (reader). Any layout change must bump kProtocolVersion.
//
// Two channels live in one block:
//  * snapshot - latest state of everything, protected by a seqlock;
//  * ring     - every simulated frame of vehicle motion. Lap timing needs all frames,
//               the reader polls much slower than the game renders.
#include <atomic>
#include <cstdint>

namespace pitwall {

constexpr char     kSharedMemoryName[] = "Local\\PitWallETS2Data";
// Under Wine and Proton a Linux program cannot see the named memory, so the block lives in a file both sides map:
// next to the plugin, or in the memory file system when that folder is read-only. Not the other way round:
// Steam from Flatpak has a memory file system of its own, and nobody outside would see the file.
constexpr char     kLinuxFile[]        = "/dev/shm/ets2-pitwall";
constexpr char     kWineFile[]         = "Z:\\dev\\shm\\ets2-pitwall";
constexpr char     kPluginSideFile[]   = "ets2-pitwall.shm";
constexpr uint32_t kProtocolMagic      = 0x4C575450; // "PTWL"
constexpr uint32_t kProtocolVersion    = 6;
constexpr uint32_t kRingCapacity       = 4096;       // over a minute at 60 fps
constexpr uint32_t kMaxWheels          = 14;
constexpr uint32_t kMaxGears           = 32;

struct MotionSample {
    double  t;                 // s, physics time; stands still while the game is paused
    double  x, y, z;           // m, world position (x east, y up, z south)
    float   heading;           // 0..1 counter-clockwise, 0 = north (-z), 0.25 = west (-x)
    float   pitch, roll;       // SDK units, fractions of a turn
    float   speed;             // m/s, negative when reversing
    float   rpm;
    float   throttle, brake, clutch; // 0..1, what the vehicle really applies
    float   steer;             // -1..1, positive = left
    float   fuel;              // l
    float   damage;            // 0..1, worst of all wear channels
    int32_t gear;              // <0 reverse, 0 neutral
    uint32_t epoch;            // changes when the physics clock restarts (save loaded etc.)
    float    slip;             // the worst wheel: -1 locked .. 0 rolling .. 1 spinning on the spot
};

struct WheelState {
    float   radius;            // m
    float   suspension;        // m
    float   angularVelocity;   // rotations per second
    float   ahead;             // m, from the reference point of the vehicle towards its nose
    uint8_t onGround, powered, steerable, reserved;
};

struct Snapshot {
    uint64_t updatedMs;        // GetTickCount64 of the last write
    uint8_t  paused;
    uint8_t  hasPlacement;     // at least one world position has been received
    uint8_t  reserved[2];
    uint32_t gameVersion;      // SCS telemetry game version: major << 16 | minor
    MotionSample motion;

    float    rpmLimit, fuelCapacity;
    float    speedLimit, cruiseSpeed;    // m/s, 0 = none
    float    navDistance, navTime;       // m, s
    float    odometer;                   // km
    float    fuelRange, fuelAverage;     // km, l/km
    float    oilPressure, airPressure;   // psi
    float    oilTemp, waterTemp, brakeTemp; // C
    float    battery;                    // V
    float    wearEngine, wearTransmission, wearCabin, wearChassis, wearWheels; // 0..1
    float    accelX, accelY, accelZ;     // m/s2, vehicle space (x right, y up, z back)
    uint32_t gameMinutes;                // in-game minutes since the first Monday

    uint8_t  engineOn, electricOn, parkingBrake, motorBrake;
    uint8_t  lowBeam, highBeam, brakeLight, reverseLight;
    uint8_t  leftBlinker, rightBlinker, hazard, wipers;
    uint8_t  fuelWarning, oilWarning, waterWarning, airWarning;
    uint8_t  batteryWarning, reserved2[3];

    uint32_t   wheelCount;
    WheelState wheels[kMaxWheels];

    uint32_t gearCount;                  // forward gears
    float    gearRatios[kMaxGears];
    float    differentialRatio;

    char     vehicleBrand[64];
    char     vehicleName[64];
    char     vehicleId[64];
};

// Slip of one wheel. The larger of both speeds is the base, so a standing start gives sane numbers too.
inline float wheelSlip(const WheelState& w, float speed) {
    if (!w.onGround || w.radius <= 0) return 0;
    const float surface = w.angularVelocity * 6.2831853f * w.radius;
    const float a = surface < 0 ? -surface : surface, b = speed < 0 ? -speed : speed;
    const float base = a > b ? a : b;
    if (base < 1.5f) return 0;                         // creeping: only noise
    return (a - b) / base;
}
// Lines are crossed by the front axle, as with the light beams of a real race. 0 when the game has not told the positions.
inline float frontAxle(const Snapshot& s) {
    float best = 0;
    for (uint32_t i = 0; i < s.wheelCount && i < kMaxWheels; ++i) if (s.wheels[i].ahead > best) best = s.wheels[i].ahead;
    return best < 10 ? best : 0;
}
inline float worstSlip(const Snapshot& s) {
    float worst = 0;
    for (uint32_t i = 0; i < s.wheelCount && i < kMaxWheels; ++i) {
        const float v = wheelSlip(s.wheels[i], s.motion.speed);
        if ((v < 0 ? -v : v) > (worst < 0 ? -worst : worst)) worst = v;
    }
    return worst;
}

struct SharedBlock {
    uint32_t magic;
    uint32_t version;
    uint32_t blockSize;
    uint32_t reserved;
    uint64_t session;                    // unique per game launch
    std::atomic<uint32_t> seq;           // odd while the snapshot is being written
    uint32_t reserved2;
    Snapshot snapshot;
    std::atomic<uint64_t> ringCount;     // total samples ever written
    MotionSample ring[kRingCapacity];
};

static_assert(std::atomic<uint64_t>::is_always_lock_free);
static_assert(sizeof(MotionSample) == 88);

} // namespace pitwall
