// Pure wheel-slip decoding and classification, independent of Windows/game
// memory so it can be unit-tested outside the game.
// Wheel layout and classification thresholds are adapted from DriveLab
// (MIT License, Copyright (c) 2026 DriveLab contributors). See
// THIRD_PARTY_NOTICES.md.

#pragma once

#include <cstdint>

namespace it_wheel {

constexpr int kMaxWheels = 16;

enum class WheelEvent : std::uint8_t {
    None = 0,
    Rolling,
    Stationary,
    Airborne,
    Wheelspin,
    BrakingSlip,
    LockUp,
    Inconsistent,
};

struct WheelSample {
    bool valid = false;
    bool driven = false;
    std::uint64_t address = 0;
    std::uint32_t contact_count = 0;
    float omega_rad_s = 0.0f;
    float radius_m = 0.0f;
    float rolling_mps = 0.0f;        // omega * radius
    float longitudinal_mps = 0.0f;   // longitudinal road speed at contact
    float lateral_mps = 0.0f;        // lateral speed at contact
    float native_long_slip = 0.0f;   // engine longitudinal slip
    float native_lat_slip = 0.0f;    // engine lateral slip
    float travel_slip = 0.0f;        // sign-aligned longitudinal slip (spin > 0, lock < 0)
    float calculated_long_slip = 0.0f;
    float consistency_error = 0.0f;
    bool consistent = false;
    float drive_slip01 = 0.0f;       // 0..1 raw spin severity
    float brake_slip01 = 0.0f;       // 0..1 raw braking-slip severity
    WheelEvent event = WheelEvent::None;
};

struct DrivetrainSample {
    bool valid = false;
    float rpm = 0.0f;
    float redline_rpm = 0.0f;
    float idle_rpm = 0.0f;
    float rpm_fraction = 0.0f;
    std::uint32_t gear = 0;
    std::uint32_t gear_count = 0;
};

struct VehicleMemSnapshot {
    bool paused = false;
    bool vehicle_valid = false;
    std::uint32_t vehicle_handle = 0;
    bool has_wheels = false;
    int wheel_count = 0;
    WheelSample wheels[kMaxWheels]{};
    DrivetrainSample drivetrain{};
};

bool decode_wheel_raw(const std::uint8_t header[0x20],
                      const std::uint8_t slip[0x40],
                      const std::uint8_t metadata[0x40],
                      float radius_m,
                      std::uint32_t contact_count,
                      std::uint64_t address,
                      WheelSample& out);

WheelEvent classify_wheel(const WheelSample& wheel,
                          float throttle,
                          float brake,
                          WheelEvent previous);

const char* event_name(WheelEvent event);

// Requires repeated evidence per wheel before confirming wheelspin/lock-up.
class SlipDetector {
public:
    void reset();
    void update(std::uint32_t vehicle_handle,
                float timestamp_s,
                WheelSample* wheels,
                int count,
                float throttle,
                float brake);

private:
    struct State {
        std::uint64_t address = 0;
        float last = 0.0f;
        WheelEvent candidate = WheelEvent::None;
        WheelEvent confirmed = WheelEvent::None;
        float since = 0.0f;
        int samples = 0;
        WheelEvent family = WheelEvent::None;
        float family_since = 0.0f;
        int family_samples = 0;
    };

    std::uint32_t vehicle_ = 0;
    State states_[kMaxWheels]{};
    int state_count_ = 0;
};

} // namespace it_wheel
