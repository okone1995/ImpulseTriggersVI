#pragma once

#include <string>

namespace it_config {
enum class MixMode {
    Overlay = 0, // original rumble + generated haptics (default)
    Native = 1,  // original rumble only
    Replace = 2, // generated haptics only
    Off = 3,     // leave SDL/XInput rumble untouched
};

struct Config {
    bool enabled = true;
    bool test_mode = false;
    float master_gain = 1.0f;

    // Left trigger / braking
    float brake_gain = 0.14f;
    float abs_freq_hz = 15.0f;
    float abs_min_brake = 0.55f;
    float abs_gain = 0.25f;
    float abs_min_decel = 3.0f;
    float abs_min_slip_deg = 6.0f;

    // Right trigger / traction
    float launch_min_throttle = 0.75f;
    float launch_gain = 0.45f;
    float launch_min_speed = 1.0f;
    float launch_max_speed = 22.0f;
    float drift_min_angle = 8.0f;
    float drift_gain = 0.55f;
    float drift_min_speed = 4.0f;
    float shift_gain = 0.28f;

    // Shared
    float damage_gain = 0.22f;
    float impact_gain = 0.60f;
    float landing_gain = 0.55f;
    float motor_floor = 0.08f;
    float max_trigger = 1.0f;

    // Output
    MixMode mix_mode = MixMode::Overlay;
    int output_hz = 80;
    int log_hz = 1;
};

Config load(const std::wstring& path);
} // namespace it_config
