#pragma once
// Truck telemetry channel names for ETS2 / ATS.
// Source: SCS Software Modding API documentation.

// ── Drivetrain ────────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_speed                          "truck.speed"
#define SCS_TELEMETRY_TRUCK_CHANNEL_engine_rpm                     "truck.engine.rpm"
#define SCS_TELEMETRY_TRUCK_CHANNEL_engine_gear                    "truck.engine.gear"
#define SCS_TELEMETRY_TRUCK_CHANNEL_displayed_gear                 "truck.hshift_gear"
#define SCS_TELEMETRY_TRUCK_CHANNEL_input_steer                    "truck.input.steer"
#define SCS_TELEMETRY_TRUCK_CHANNEL_input_throttle                 "truck.input.throttle"
#define SCS_TELEMETRY_TRUCK_CHANNEL_input_brake                    "truck.input.brake"
#define SCS_TELEMETRY_TRUCK_CHANNEL_input_clutch                   "truck.input.clutch"

// ── Engine state ──────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_engine_enabled                 "truck.engine.enabled"
#define SCS_TELEMETRY_TRUCK_CHANNEL_electric_enabled               "truck.electric.enabled"

// ── Navigation ────────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_navigation_speed_limit         "truck.navigation.speed.limit"
#define SCS_TELEMETRY_TRUCK_CHANNEL_navigation_distance            "truck.navigation.distance"
#define SCS_TELEMETRY_TRUCK_CHANNEL_odometer                       "truck.odometer"
#define SCS_TELEMETRY_TRUCK_CHANNEL_cruise_control                 "truck.cruise_control"
#define SCS_TELEMETRY_TRUCK_CHANNEL_cruise_control_speed           "truck.cruise_control.speed"

// ── Fuel ─────────────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_fuel                           "truck.fuel"
#define SCS_TELEMETRY_TRUCK_CHANNEL_fuel_range                     "truck.fuel.range"
#define SCS_TELEMETRY_TRUCK_CHANNEL_fuel_average_consumption       "truck.fuel.consumption.average"
#define SCS_TELEMETRY_TRUCK_CHANNEL_fuel_warning                   "truck.fuel.warning"

// ── Engine health ─────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_oil_pressure                   "truck.engine.oil.pressure"
#define SCS_TELEMETRY_TRUCK_CHANNEL_oil_pressure_warning           "truck.engine.oil.pressure.warning"
#define SCS_TELEMETRY_TRUCK_CHANNEL_oil_temperature                "truck.engine.oil.temperature"
#define SCS_TELEMETRY_TRUCK_CHANNEL_water_temperature              "truck.engine.water.temperature"
#define SCS_TELEMETRY_TRUCK_CHANNEL_water_temperature_warning      "truck.engine.water.temperature.warning"
#define SCS_TELEMETRY_TRUCK_CHANNEL_brake_temperature              "truck.brake.temperature"
#define SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure             "truck.brake.air.pressure"
#define SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure_warning     "truck.brake.air.pressure.warning"
#define SCS_TELEMETRY_TRUCK_CHANNEL_brake_air_pressure_emergency   "truck.brake.air.pressure.emergency"
#define SCS_TELEMETRY_TRUCK_CHANNEL_battery_voltage                "truck.electric.voltage.battery"
#define SCS_TELEMETRY_TRUCK_CHANNEL_battery_voltage_warning        "truck.electric.voltage.warning"
#define SCS_TELEMETRY_TRUCK_CHANNEL_adblue_warning                 "truck.adblue.warning"

// ── Wear ──────────────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_wear_engine                    "truck.wear.engine"
#define SCS_TELEMETRY_TRUCK_CHANNEL_wear_transmission              "truck.wear.transmission"
#define SCS_TELEMETRY_TRUCK_CHANNEL_wear_cabin                     "truck.wear.cabin"
#define SCS_TELEMETRY_TRUCK_CHANNEL_wear_chassis                   "truck.wear.chassis"
#define SCS_TELEMETRY_TRUCK_CHANNEL_wear_wheels                    "truck.wear.wheels"

// ── Brakes & chassis ─────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_parking_brake                  "truck.brakes.parking"
#define SCS_TELEMETRY_TRUCK_CHANNEL_motor_brake                    "truck.brakes.motor"
#define SCS_TELEMETRY_TRUCK_CHANNEL_differential_lock              "truck.differential_lock"
#define SCS_TELEMETRY_TRUCK_CHANNEL_lift_axle                      "truck.lift_axle"
#define SCS_TELEMETRY_TRUCK_CHANNEL_retarder_level                 "truck.retarder.steps"

// ── Lights ────────────────────────────────────────────────────────────────────
#define SCS_TELEMETRY_TRUCK_CHANNEL_light_parking                  "truck.light.parking"
#define SCS_TELEMETRY_TRUCK_CHANNEL_light_low_beam                 "truck.light.beam.low"
#define SCS_TELEMETRY_TRUCK_CHANNEL_light_high_beam                "truck.light.beam.high"
#define SCS_TELEMETRY_TRUCK_CHANNEL_light_beacon                   "truck.light.beacon"
#define SCS_TELEMETRY_TRUCK_CHANNEL_light_brake                    "truck.light.brake"
#define SCS_TELEMETRY_TRUCK_CHANNEL_light_reverse                  "truck.light.reverse"
#define SCS_TELEMETRY_TRUCK_CHANNEL_wipers                         "truck.wipers"
#define SCS_TELEMETRY_TRUCK_CHANNEL_blinker_left                   "truck.blinker.left.active"
#define SCS_TELEMETRY_TRUCK_CHANNEL_blinker_right                  "truck.blinker.right.active"
#define SCS_TELEMETRY_TRUCK_CHANNEL_hazard_warning                 "truck.hazard.warning"

// ── Per-wheel (pass wheel index; slots with radius < 0.05 are unoccupied) ────
#define SCS_TELEMETRY_TRUCK_CHANNEL_wheel_susp_deflection          "truck.wheel.suspension.deflection"
#define SCS_TELEMETRY_TRUCK_CHANNEL_wheel_on_ground                "truck.wheel.on_ground"
#define SCS_TELEMETRY_TRUCK_CHANNEL_wheel_velocity                 "truck.wheel.velocity"

// ── Truck configuration attribute names ──────────────────────────────────────
// Delivered via SCS_TELEMETRY_EVENT_configuration with id == "truck"
#define SCS_TELEMETRY_TRUCK_ATTRIBUTE_fuel_capacity                "fuel.capacity"
#define SCS_TELEMETRY_TRUCK_ATTRIBUTE_rpm_limit                    "rpm.limit"
#define SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_count                  "wheel.count"
#define SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_radius                 "wheel.radius"
#define SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_powered                "wheel.powered"
#define SCS_TELEMETRY_TRUCK_ATTRIBUTE_wheel_simulated              "wheel.simulated"

// ── Job configuration attribute names ────────────────────────────────────────
// Delivered via SCS_TELEMETRY_EVENT_configuration with id == "job"
#define SCS_TELEMETRY_JOB_ATTRIBUTE_cargo                          "cargo"
#define SCS_TELEMETRY_JOB_ATTRIBUTE_cargo_mass                     "cargo.mass"
#define SCS_TELEMETRY_JOB_ATTRIBUTE_destination_city               "destination.city"
#define SCS_TELEMETRY_JOB_ATTRIBUTE_source_city                    "source.city"
#define SCS_TELEMETRY_JOB_ATTRIBUTE_planned_distance_km            "planned_distance_km"
