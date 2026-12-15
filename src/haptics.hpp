#pragma once

#include "config.hpp"

#include <cstdint>

namespace it_haptics {
struct WheelFeedback {
    bool valid = false;
    bool wheelspin = false;
    bool lockup = false;
    float drive_slip01 = 0.0f;   // 0..1 driven-wheel spin severity
    float brake_slip01 = 0.0f;   // 0..1 braking slip severity
    float lateral_slip = 0.0f;   // raw lateral slip magnitude (DriveLab scale)
    float speed_mps = 0.0f;
};

struct Sample {
    bool valid = false;
    bool airborne = false;
    float speed = 0.0f;
    float local_x = 0.0f;
    float local_y = 0.0f;
    float local_z = 0.0f;
    float engine_health = 1.0f;
    float throttle = 0.0f; // 0..1, right trigger
    float brake = 0.0f;    // 0..1, left trigger
    std::uint64_t now_ms = 0;
    WheelFeedback wheel;
};

struct Motors {
    float lt = 0.0f;
    float rt = 0.0f;
};

void reset();
Motors update(const Sample& sample, const it_config::Config& config);
} // namespace it_haptics
