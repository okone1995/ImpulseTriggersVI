#pragma once

#include <string>

namespace it_config {
struct Config {
    bool enabled = true;
    bool test_mode = false;
    float master_gain = 1.0f;

    // Raw trigger shaping. Deadzone and saturation are in 0..1; gamma 1 = linear.
    float brake_deadzone = 0.0f;
    float brake_saturation = 1.0f;
    float brake_gamma = 1.0f;
    float throttle_deadzone = 0.0f;
    float throttle_saturation = 1.0f;
    float throttle_gamma = 1.0f;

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
    int output_hz = 80;
    int log_hz = 1;
};

Config load(const std::wstring& path);
} // namespace it_config
