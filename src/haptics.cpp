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
float g_wheel_rt = 0.0f;
float g_wheel_lt = 0.0f;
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

float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float normalize_slip(float value, float onset, float full) {
    if (!std::isfinite(value)) return 0.0f;
    const float span = std::max(full - onset, 0.0001f);
    return std::clamp((value - onset) / span, 0.0f, 1.0f);
}

float speed_weight(float speed) {
    constexpr float low = 5.0f;
    constexpr float high = 25.0f;
    constexpr float floor = 0.5f;
    if (!std::isfinite(speed) || speed <= low) return 1.0f;
    if (speed >= high) return floor;
    const float t = (speed - low) / (high - low);
    const float taper = t * t * (3.0f - 2.0f * t);
    return 1.0f - (1.0f - floor) * taper;
}

float response_alpha(float dt, float tau) {
    return 1.0f - std::exp(-dt / std::max(tau, 0.001f));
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
    g_wheel_rt = 0.0f;
    g_wheel_lt = 0.0f;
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

    const int gear = gear_for_speed(speed);
    if (gear > g_prev_gear && s.throttle > 0.25f) {
        start_pulse(g_shift, s.now_ms, 120, c.shift_gain * s.throttle);
    }
    g_prev_gear = gear;

    const float throttle = std::clamp(s.throttle, 0.0f, 1.0f);
    const float brake = std::clamp(s.brake, 0.0f, 1.0f);

    // Left trigger: light braking + frame-rate independent ABS pulsing.
    float lt = 0.0f;
    if (!s.airborne && brake > 0.18f && speed > 3.0f) {
        lt = c.brake_gain * brake;
    }
    float rt = 0.0f;
    const bool use_wheel = c.slip_source == "wheel" && s.wheel.valid;
    if (use_wheel) {
        // Left trigger: braking-slip severity from confirmed wheel events.
        const float lt_target =
            (!s.airborne && brake > 0.1f && speed > 3.0f)
                ? smoothstep01(normalize_slip(s.wheel.brake_slip01, c.wheel_brake_onset, c.wheel_brake_full))
                : 0.0f;
        const float lt_tau = lt_target > g_wheel_lt ? c.wheel_lt_attack_s : c.wheel_lt_release_s;
        g_wheel_lt += (lt_target - g_wheel_lt) * response_alpha(dt, lt_tau);
        if (g_wheel_lt > 0.002f) {
            g_abs_phase += 2.0f * kPi * std::max(c.abs_freq_hz, 1.0f) * dt;
            if (g_abs_phase > 2.0f * kPi) g_abs_phase -= 2.0f * kPi;
            const float pulse = 0.5f + 0.5f * std::sin(g_abs_phase);
            lt = std::max(lt, c.wheel_abs_gain * g_wheel_lt * pulse);
        }

        // Right trigger: continuous driven-wheel spin + lateral slip.
        float drive_target = 0.0f;
        if (!s.airborne && throttle > 0.1f && s.wheel.wheelspin) {
            const float n = normalize_slip(s.wheel.drive_slip01, c.wheel_drive_onset, c.wheel_drive_full);
            const float shaped = 0.55f * n + 0.45f * smoothstep01(n);
            drive_target = c.wheel_drive_gain * shaped * speed_weight(speed);
        }
        float lateral_target = 0.0f;
        if (!s.airborne && speed > c.drift_min_speed) {
            const float n = normalize_slip(s.wheel.lateral_slip, c.wheel_lateral_onset, c.wheel_lateral_full);
            lateral_target = c.wheel_lateral_gain * smoothstep01(n) * std::clamp(speed / 15.0f, 0.0f, 1.0f);
        }
        const float rt_target = std::max(drive_target, lateral_target);
        const float rt_tau = rt_target > g_wheel_rt ? c.wheel_rt_attack_s : c.wheel_rt_release_s;
        g_wheel_rt += (rt_target - g_wheel_rt) * response_alpha(dt, rt_tau);
        rt = std::max(rt, g_wheel_rt);
    } else {
        g_wheel_rt = 0.0f;
        g_wheel_lt = 0.0f;
        const bool abs_active = !s.airborne && brake > c.abs_min_brake && speed > 3.0f &&
                                (g_a_long < -c.abs_min_decel || slip > c.abs_min_slip_deg);
        if (abs_active) {
            g_abs_phase += 2.0f * kPi * std::max(c.abs_freq_hz, 1.0f) * dt;
            if (g_abs_phase > 2.0f * kPi) g_abs_phase -= 2.0f * kPi;
            const float pulse = 0.5f + 0.5f * std::sin(g_abs_phase);
            lt = std::max(lt, c.abs_gain * brake * pulse);
        }
        // Right trigger: launch slip, drift, upshift and engine damage.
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
