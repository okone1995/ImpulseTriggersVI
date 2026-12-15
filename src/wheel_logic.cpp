// Adapted from DriveLab (MIT License, Copyright (c) 2026 DriveLab contributors):
// wheel_slip.py decode/classify/SlipDetector logic. Pure code, no game/Windows
// dependencies, so it can be tested offline.

#include "wheel_logic.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace it_wheel {
namespace {
float read_f32(const std::uint8_t* p) {
    float v = 0.0f;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

std::uint32_t read_u32(const std::uint8_t* p) {
    std::uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

float clamp01(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

bool live_address(const WheelSample* wheels, int count, std::uint64_t address) {
    for (int i = 0; i < count; ++i) {
        if (wheels[i].address == address) return true;
    }
    return false;
}
} // namespace

bool decode_wheel_raw(const std::uint8_t header[0x20],
                      const std::uint8_t slip[0x40],
                      const std::uint8_t metadata[0x40],
                      float radius_m,
                      std::uint32_t contact_count,
                      std::uint64_t address,
                      WheelSample& out) {
    const float omega = read_f32(header + 0x14);
    const float native_lat_slip = read_f32(slip + 0x00);
    const float native_long_slip = read_f32(slip + 0x04);
    const float lateral = read_f32(slip + 0x30);
    const float longitudinal = read_f32(slip + 0x34);
    const bool driven = (read_u32(metadata + 0x38) & 0x10u) != 0;

    if (!std::isfinite(omega) || !std::isfinite(radius_m) ||
        !std::isfinite(native_lat_slip) || !std::isfinite(native_long_slip) ||
        !std::isfinite(lateral) || !std::isfinite(longitudinal)) {
        out = {};
        return false;
    }
    if (!(radius_m >= 0.1f && radius_m <= 3.0f) || std::fabs(omega) > 1000.0f ||
        std::fabs(native_long_slip) > 10.001f ||
        std::max(std::fabs(lateral), std::fabs(longitudinal)) > 300.0f ||
        contact_count > 16) {
        out = {};
        return false;
    }

    const float rolling = omega * radius_m;
    const float calculated = std::clamp(
        (rolling - longitudinal) / std::max(0.3f, std::fabs(longitudinal)), -10.0f, 10.0f);
    const float direction = std::copysign(1.0f, std::fabs(longitudinal) > 0.3f ? longitudinal : rolling);
    const float travel_slip = native_long_slip * direction;
    const float error = std::fabs(native_long_slip - calculated);
    const bool consistent = error <= 0.08f + 0.15f * std::fabs(native_long_slip);

    out = {};
    out.valid = true;
    out.driven = driven;
    out.address = address;
    out.contact_count = contact_count;
    out.omega_rad_s = omega;
    out.radius_m = radius_m;
    out.rolling_mps = rolling;
    out.longitudinal_mps = longitudinal;
    out.lateral_mps = lateral;
    out.native_long_slip = native_long_slip;
    out.native_lat_slip = native_lat_slip;
    out.travel_slip = travel_slip;
    out.calculated_long_slip = calculated;
    out.consistency_error = error;
    out.consistent = consistent;
    out.drive_slip01 = driven ? clamp01(travel_slip) : 0.0f;
    out.brake_slip01 = clamp01(-travel_slip);
    out.event = WheelEvent::None;
    return true;
}

WheelEvent classify_wheel(const WheelSample& wheel,
                          float throttle,
                          float brake,
                          WheelEvent previous) {
    if (!wheel.valid) return WheelEvent::None;
    if (wheel.contact_count == 0) return WheelEvent::Airborne;
    if (wheel.consistency_error > 0.08f + 0.15f * std::fabs(wheel.native_long_slip)) {
        return WheelEvent::Inconsistent;
    }

    const float road = std::fabs(wheel.longitudinal_mps);
    const float rolling = std::fabs(wheel.rolling_mps);
    const float slip = wheel.travel_slip;

    // In stock reverse, RT brakes and LT drives; otherwise LT is the brake.
    const float brake_input = wheel.longitudinal_mps < -1.0f ? throttle : brake;
    if (brake_input > 0.1f && road >= 3.0f) {
        if (slip <= -0.85f && rolling <= std::max(0.4f, road * 0.1f)) {
            return WheelEvent::LockUp;
        }
        const float threshold = (previous == WheelEvent::BrakingSlip || previous == WheelEvent::LockUp)
                                    ? -0.1f
                                    : -0.18f;
        if (slip <= threshold && (1.0f - std::min(1.0f, rolling / road)) * road >= 1.0f) {
            return WheelEvent::BrakingSlip;
        }
    }

    const float threshold = previous == WheelEvent::Wheelspin ? 0.1f : 0.18f;
    if (wheel.driven && slip >= threshold && rolling - road >= 1.0f &&
        (road >= 1.0f || rolling >= 3.0f)) {
        return WheelEvent::Wheelspin;
    }
    return (road >= 1.0f || rolling >= 1.0f) ? WheelEvent::Rolling : WheelEvent::Stationary;
}

const char* event_name(WheelEvent event) {
    switch (event) {
        case WheelEvent::None: return "none";
        case WheelEvent::Rolling: return "rolling";
        case WheelEvent::Stationary: return "stationary";
        case WheelEvent::Airborne: return "airborne";
        case WheelEvent::Wheelspin: return "wheelspin";
        case WheelEvent::BrakingSlip: return "braking_slip";
        case WheelEvent::LockUp: return "lock_up";
        case WheelEvent::Inconsistent: return "inconsistent";
        default: return "?";
    }
}

void SlipDetector::reset() {
    vehicle_ = 0;
    state_count_ = 0;
    for (auto& state : states_) state = {};
}

void SlipDetector::update(std::uint32_t vehicle_handle,
                          float timestamp_s,
                          WheelSample* wheels,
                          int count,
                          float throttle,
                          float brake) {
    if (!wheels || count <= 0) {
        reset();
        return;
    }
    count = std::min(count, kMaxWheels);
    if (vehicle_handle != vehicle_) {
        reset();
        vehicle_ = vehicle_handle;
    }

    // Drop state for wheels that disappeared (wheel array changed).
    State kept[kMaxWheels]{};
    int kept_count = 0;
    for (int i = 0; i < state_count_; ++i) {
        if (live_address(wheels, count, states_[i].address)) {
            kept[kept_count++] = states_[i];
        }
    }
    state_count_ = kept_count;
    for (int i = 0; i < kept_count; ++i) states_[i] = kept[i];

    for (int i = 0; i < count; ++i) {
        WheelSample& wheel = wheels[i];
        State* state = nullptr;
        for (int s = 0; s < state_count_; ++s) {
            if (states_[s].address == wheel.address) {
                state = &states_[s];
                break;
            }
        }
        const bool fresh = state == nullptr ||
                           !(timestamp_s - state->last > 0.0f && timestamp_s - state->last <= 0.3f);
        if (fresh) {
            if (!state) {
                if (state_count_ >= kMaxWheels) {
                    wheel.event = WheelEvent::None;
                    continue;
                }
                state = &states_[state_count_++];
            }
            *state = {};
            state->address = wheel.address;
            state->since = timestamp_s;
            state->family_since = timestamp_s;
        }

        const WheelEvent candidate = classify_wheel(wheel, throttle, brake, state->confirmed);
        const WheelEvent family = (candidate == WheelEvent::BrakingSlip || candidate == WheelEvent::LockUp)
                                      ? WheelEvent::BrakingSlip
                                      : candidate;
        if (family != state->family) {
            state->family = family;
            state->family_since = timestamp_s;
            state->family_samples = 0;
        }
        ++state->family_samples;

        if (candidate != state->candidate) {
            state->candidate = candidate;
            state->since = timestamp_s;
            state->samples = 0;
        }
        ++state->samples;

        const bool active = family == WheelEvent::BrakingSlip || family == WheelEvent::Wheelspin;
        const float age = timestamp_s - state->since;
        const bool strong_fast = candidate == WheelEvent::Wheelspin &&
                                 wheel.travel_slip >= 0.65f &&
                                 wheel.consistency_error <= 0.08f + 0.15f * std::fabs(wheel.native_long_slip);
        const bool severity_confirmed = state->samples >= 2 &&
                                        (age >= 0.08f || (strong_fast && age >= 0.025f));

        if (!active) {
            state->confirmed = WheelEvent::None;
        } else if (family == WheelEvent::BrakingSlip) {
            const bool family_confirmed = state->family_samples >= 2 &&
                                          timestamp_s - state->family_since >= 0.08f;
            state->confirmed = family_confirmed
                                   ? (candidate == WheelEvent::LockUp && severity_confirmed
                                          ? WheelEvent::LockUp
                                          : WheelEvent::BrakingSlip)
                                   : WheelEvent::None;
        } else if (severity_confirmed) {
            state->confirmed = candidate;
        } else if (state->confirmed != candidate) {
            state->confirmed = WheelEvent::None;
        }
        state->last = timestamp_s;
        wheel.event = state->confirmed;
    }
}

} // namespace it_wheel
