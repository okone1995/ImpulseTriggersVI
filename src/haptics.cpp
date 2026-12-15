#include "haptics.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace it_haptics {
namespace {
constexpr float kPi = 3.14159265358979323846f;

struct Pulse {
    std::uint64_t start = 0;
    std::uint64_t end = 0;
    float strength = 0.0f;
};

bool g_have_prev = false;
std::uint64_t g_prev_ms = 0;
float g_prev_speed = 0.0f;
float g_prev_forward = 0.0f;
float g_prev_vertical = 0.0f;
float g_a_long = 0.0f;
bool g_was_air = false;
int g_prev_gear = 1;
float g_abs_phase = 0.0f;
float g_damage_phase = 0.0f;
Pulse g_shift;
Pulse g_impact;
Pulse g_landing;

float pulse_at(const Pulse& p, std::uint64_t now) {
    if (p.end <= p.start || now >= p.end) return 0.0f;
    const float t = static_cast<float>(now - p.start) / static_cast<float>(p.end - p.start);
    return p.strength * (1.0f - std::clamp(t, 0.0f, 1.0f));
}

void start_pulse(Pulse& p, std::uint64_t now, std::uint64_t duration_ms, float strength) {
    p.start = now;
    p.end = now + duration_ms;
    p.strength = strength;
}

int gear_for_speed(float speed) {
    if (speed < 5.0f) return 1;
    if (speed < 12.0f) return 2;
    if (speed < 22.0f) return 3;
    if (speed < 35.0f) return 4;
    return 5;
}

float shape(float v, const it_config::Config& c) {
    if (!(v > 0.0f) || c.master_gain <= 0.0f) return 0.0f;
    v *= c.master_gain;
    if (v < 0.02f) return 0.0f;
    v = std::max(v, c.motor_floor);
    return std::clamp(v, 0.0f, c.max_trigger);
}

float approach(float current, float target, float alpha) {
    return current + (target - current) * alpha;
}

// Map raw trigger travel through deadzone, saturation and gamma. Defaults
// (0, 1, 1) leave the value unchanged.
float shape_input(float v, float deadzone, float saturation, float gamma) {
    if (!std::isfinite(v)) return 0.0f;
    const float dz = std::isfinite(deadzone) ? std::clamp(deadzone, 0.0f, 0.95f) : 0.0f;
    const float sat = std::isfinite(saturation) ? std::clamp(saturation, dz + 0.01f, 1.0f) : 1.0f;
    const float g = std::isfinite(gamma) ? std::clamp(gamma, 0.1f, 4.0f) : 1.0f;
    const float t = std::clamp((v - dz) / (sat - dz), 0.0f, 1.0f);
    return std::pow(t, g);
}
} // namespace

void reset() {
    g_have_prev = false;
    g_prev_ms = 0;
    g_prev_speed = 0.0f;
    g_prev_forward = 0.0f;
    g_prev_vertical = 0.0f;
    g_a_long = 0.0f;
    g_was_air = false;
    g_prev_gear = 1;
    g_abs_phase = 0.0f;
    g_damage_phase = 0.0f;
    g_shift = {};
    g_impact = {};
    g_landing = {};
}

Motors update(const Sample& s, const it_config::Config& c) {
    if (!c.enabled || !s.valid) {
        reset();
        return {};
    }

    if (!g_have_prev) {
        g_prev_ms = s.now_ms;
        g_prev_speed = s.speed;
        g_prev_forward = s.local_y;
        g_prev_vertical = s.local_z;
        g_was_air = s.airborne;
        g_prev_gear = gear_for_speed(s.speed);
        g_have_prev = true;
        return {};
    }

    float dt = static_cast<float>(s.now_ms - g_prev_ms) / 1000.0f;
    if (dt <= 0.0001f || dt > 0.15f) dt = 1.0f / 60.0f;
    g_prev_ms = s.now_ms;

    const float speed = std::max(s.speed, 0.0f);
    const float vf = s.local_y;
    const float lateral = s.local_x;
    const float vertical = s.local_z;
    const float slip = std::atan2(std::fabs(lateral), std::max(std::fabs(vf), 2.5f)) * (180.0f / kPi);

    const float raw_long = (vf - g_prev_forward) / dt;
    g_a_long = approach(g_a_long, std::clamp(raw_long, -60.0f, 60.0f), 0.25f);

    const float drop = g_prev_speed - speed;
    if (!s.airborne && drop > 5.0f) {
        start_pulse(g_impact, s.now_ms, 250,
                    c.impact_gain * std::clamp(drop / 20.0f, 0.3f, 1.0f));
    }
    if (g_was_air && !s.airborne) {
        start_pulse(g_landing, s.now_ms, 180,
                    c.landing_gain * std::clamp(std::fabs(g_prev_vertical) / 15.0f, 0.2f, 1.0f));
    }

    const float throttle = shape_input(s.throttle, c.throttle_deadzone,
                                       c.throttle_saturation, c.throttle_gamma);
    const float brake = shape_input(s.brake, c.brake_deadzone,
                                    c.brake_saturation, c.brake_gamma);

    const int gear = gear_for_speed(speed);
    if (gear > g_prev_gear && throttle > 0.25f) {
        start_pulse(g_shift, s.now_ms, 120, c.shift_gain * throttle);
    }
    g_prev_gear = gear;

    // Left trigger: light braking + frame-rate independent ABS pulsing.
    float lt = 0.0f;
    if (!s.airborne && brake > 0.18f && speed > 3.0f) {
        lt = c.brake_gain * brake;
    }
    const bool abs_active = !s.airborne && brake > c.abs_min_brake && speed > 3.0f &&
                            (g_a_long < -c.abs_min_decel || slip > c.abs_min_slip_deg);
    if (abs_active) {
        g_abs_phase += 2.0f * kPi * std::max(c.abs_freq_hz, 1.0f) * dt;
        if (g_abs_phase > 2.0f * kPi) g_abs_phase -= 2.0f * kPi;
        const float pulse = 0.5f + 0.5f * std::sin(g_abs_phase);
        lt = std::max(lt, c.abs_gain * brake * pulse);
    }

    // Right trigger: launch slip, drift, upshift and engine damage.
    float rt = 0.0f;
    if (!s.airborne && throttle > c.launch_min_throttle &&
        speed >= c.launch_min_speed && speed < c.launch_max_speed && g_a_long > 1.0f) {
        const float launch = c.launch_gain * throttle * std::clamp((g_a_long - 1.0f) / 5.0f, 0.0f, 1.0f);
        rt = std::max(rt, launch);
    }
    if (!s.airborne && speed > c.drift_min_speed && slip > c.drift_min_angle) {
        const float angle_t = std::clamp((slip - c.drift_min_angle) / std::max(35.0f - c.drift_min_angle, 1.0f), 0.0f, 1.0f);
        const float speed_t = std::clamp(speed / 15.0f, 0.0f, 1.0f);
        rt = std::max(rt, c.drift_gain * angle_t * speed_t);
    }
    if (s.engine_health < 0.4f && throttle > 0.1f) {
        g_damage_phase += 2.0f * kPi * 9.0f * dt;
        if (g_damage_phase > 2.0f * kPi) g_damage_phase -= 2.0f * kPi;
        const float damage = c.damage_gain * ((0.4f - s.engine_health) / 0.4f) * throttle *
                             (0.5f + 0.5f * std::sin(g_damage_phase));
        rt = std::max(rt, damage);
    }

    const float shift = pulse_at(g_shift, s.now_ms);
    const float impact = pulse_at(g_impact, s.now_ms);
    const float landing = pulse_at(g_landing, s.now_ms);
    rt = std::max(rt, shift);

    const float both = std::max(impact, landing);
    lt = std::max(lt, both);
    rt = std::max(rt, both);

    g_prev_speed = speed;
    g_prev_forward = vf;
    g_prev_vertical = vertical;
    g_was_air = s.airborne;

    return {shape(lt, c), shape(rt, c)};
}
} // namespace it_haptics
