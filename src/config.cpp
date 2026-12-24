#include "config.hpp"

#include <windows.h>
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cwchar>
#include <filesystem>
#include <fstream>

namespace it_config {
namespace {
float getf(const std::wstring& path, const wchar_t* section, const wchar_t* key, float def) {
    wchar_t buf[64]{};
    GetPrivateProfileStringW(section, key, L"", buf, 64, path.c_str());
    if (!buf[0]) return def;
    wchar_t* end = nullptr;
    const float v = std::wcstof(buf, &end);
    return end && *end == L'\0' ? v : def;
}

int geti(const std::wstring& path, const wchar_t* section, const wchar_t* key, int def) {
    wchar_t buf[64]{};
    GetPrivateProfileStringW(section, key, L"", buf, 64, path.c_str());
    if (!buf[0]) return def;
    wchar_t* end = nullptr;
    errno = 0;
    const long v = std::wcstol(buf, &end, 10);
    if (end == buf || *end != L'\0' || errno == ERANGE || v < INT_MIN || v > INT_MAX) return def;
    return static_cast<int>(v);
}

float clampf(float v, float lo, float hi, float def) {
    if (!std::isfinite(v)) return def;
    return std::clamp(v, lo, hi);
}

int clampi(int v, int lo, int hi) {
    return std::clamp(v, lo, hi);
}

// Keep values inside the ranges the haptics engine and GameInput expect.
// A bad edit should degrade to the default, not produce a NaN motor value.
void sanitize(Config& c) {
    c.master_gain = clampf(c.master_gain, 0.0f, 2.0f, 1.0f);

    c.brake_gain = clampf(c.brake_gain, 0.0f, 1.0f, 0.14f);
    c.abs_freq_hz = clampf(c.abs_freq_hz, 1.0f, 200.0f, 15.0f);
    c.abs_min_brake = clampf(c.abs_min_brake, 0.0f, 1.0f, 0.55f);
    c.abs_gain = clampf(c.abs_gain, 0.0f, 1.0f, 0.25f);
    c.abs_min_decel = clampf(c.abs_min_decel, 0.0f, 60.0f, 3.0f);
    c.abs_min_slip_deg = clampf(c.abs_min_slip_deg, 0.0f, 90.0f, 6.0f);

    c.launch_min_throttle = clampf(c.launch_min_throttle, 0.0f, 1.0f, 0.75f);
    c.launch_gain = clampf(c.launch_gain, 0.0f, 1.0f, 0.45f);
    c.launch_min_speed = clampf(c.launch_min_speed, 0.0f, 100.0f, 1.0f);
    c.launch_max_speed = clampf(c.launch_max_speed, 0.0f, 100.0f, 22.0f);
    if (c.launch_max_speed < c.launch_min_speed) c.launch_max_speed = c.launch_min_speed;

    c.drift_min_angle = clampf(c.drift_min_angle, 0.0f, 90.0f, 8.0f);
    c.drift_gain = clampf(c.drift_gain, 0.0f, 1.0f, 0.55f);
    c.drift_min_speed = clampf(c.drift_min_speed, 0.0f, 100.0f, 4.0f);
    c.shift_gain = clampf(c.shift_gain, 0.0f, 1.0f, 0.28f);

    c.damage_gain = clampf(c.damage_gain, 0.0f, 1.0f, 0.22f);
    c.impact_gain = clampf(c.impact_gain, 0.0f, 1.0f, 0.60f);
    c.landing_gain = clampf(c.landing_gain, 0.0f, 1.0f, 0.55f);
    c.motor_floor = clampf(c.motor_floor, 0.0f, 1.0f, 0.08f);
    c.max_trigger = clampf(c.max_trigger, 0.0f, 1.0f, 1.0f);
    c.trigger_to_grip_gain = clampf(c.trigger_to_grip_gain, 0.0f, 1.0f, 0.0f);
    c.grip_to_trigger_gain = clampf(c.grip_to_trigger_gain, 0.0f, 1.0f, 0.0f);

    c.wheel_drive_gain = clampf(c.wheel_drive_gain, 0.0f, 1.0f, 0.55f);
    c.wheel_lateral_gain = clampf(c.wheel_lateral_gain, 0.0f, 1.0f, 0.35f);
    c.wheel_abs_gain = clampf(c.wheel_abs_gain, 0.0f, 1.0f, 0.35f);
    c.wheel_drive_onset = clampf(c.wheel_drive_onset, 0.0f, 10.0f, 0.10f);
    c.wheel_drive_full = clampf(c.wheel_drive_full, 0.0f, 10.0f, 0.85f);
    if (c.wheel_drive_full < c.wheel_drive_onset + 0.01f) {
        c.wheel_drive_full = c.wheel_drive_onset + 0.01f;
    }
    c.wheel_brake_onset = clampf(c.wheel_brake_onset, 0.0f, 10.0f, 0.08f);
    c.wheel_brake_full = clampf(c.wheel_brake_full, 0.0f, 10.0f, 0.55f);
    if (c.wheel_brake_full < c.wheel_brake_onset + 0.01f) {
        c.wheel_brake_full = c.wheel_brake_onset + 0.01f;
    }
    c.wheel_lateral_onset = clampf(c.wheel_lateral_onset, 0.0f, 10.0f, 0.25f);
    c.wheel_lateral_full = clampf(c.wheel_lateral_full, 0.0f, 10.0f, 0.75f);
    if (c.wheel_lateral_full < c.wheel_lateral_onset + 0.01f) {
        c.wheel_lateral_full = c.wheel_lateral_onset + 0.01f;
    }
    c.wheel_rt_attack_s = clampf(c.wheel_rt_attack_s, 0.001f, 5.0f, 0.16f);
    c.wheel_rt_release_s = clampf(c.wheel_rt_release_s, 0.001f, 5.0f, 0.26f);
    c.wheel_lt_attack_s = clampf(c.wheel_lt_attack_s, 0.001f, 5.0f, 0.06f);
    c.wheel_lt_release_s = clampf(c.wheel_lt_release_s, 0.001f, 5.0f, 0.12f);

    c.output_hz = clampi(c.output_hz, 20, 240);
    c.log_hz = clampi(c.log_hz, 0, 60);

    if (c.slip_source != "wheel" && c.slip_source != "body") c.slip_source = "wheel";
}

std::string getstr(const std::wstring& path, const wchar_t* section, const wchar_t* key, const char* def) {
    wchar_t buf[64]{};
    GetPrivateProfileStringW(section, key, L"", buf, 64, path.c_str());
    if (!buf[0]) return def;
    char out[64]{};
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, out, sizeof(out), nullptr, nullptr);
    return out;
}

MixMode get_mix_mode(const std::wstring& path) {
    wchar_t buf[32]{};
    GetPrivateProfileStringW(L"output", L"mix_mode", L"overlay", buf, 32, path.c_str());
    if (_wcsicmp(buf, L"native") == 0) return MixMode::Native;
    if (_wcsicmp(buf, L"replace") == 0) return MixMode::Replace;
    if (_wcsicmp(buf, L"off") == 0) return MixMode::Off;
    return MixMode::Overlay;
}

void write_defaults(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    std::ofstream f(std::filesystem::path(path), std::ios::out | std::ios::trunc);
    if (!f) return;
    f << "; ImpulseTriggersVI - Xbox impulse trigger haptics for GTA VI / larp\n"
         "; All values reload automatically when the file changes.\n"
         "[general]\n"
         "enabled=1\n"
         "test_mode=0\n"
         "master_gain=1.0\n"
         "\n"
         "[left_trigger]\n"
         "brake_gain=0.14\n"
         "abs_freq_hz=15\n"
         "abs_min_brake=0.55\n"
         "abs_gain=0.25\n"
         "abs_min_decel=3.0\n"
         "abs_min_slip_deg=6.0\n"
         "\n"
         "[right_trigger]\n"
         "launch_min_throttle=0.75\n"
         "launch_gain=0.45\n"
         "launch_min_speed=1.0\n"
         "launch_max_speed=22.0\n"
         "drift_min_angle=8.0\n"
         "drift_gain=0.55\n"
         "drift_min_speed=4.0\n"
         "shift_gain=0.28\n"
         "\n"
         "[shared]\n"
         "damage_gain=0.22\n"
         "impact_gain=0.60\n"
         "landing_gain=0.55\n"
         "motor_floor=0.08\n"
         "max_trigger=1.0\n"
         "trigger_to_grip_gain=0.0\n"
         "grip_to_trigger_gain=0.0\n"
         "\n"
         "[wheel]\n"
         "slip_source=wheel\n"
         "drive_gain=0.55\n"
         "lateral_gain=0.35\n"
         "abs_gain=0.35\n"
         "drive_onset=0.10\n"
         "drive_full=0.85\n"
         "brake_onset=0.08\n"
         "brake_full=0.55\n"
         "lateral_onset=0.25\n"
         "lateral_full=0.75\n"
         "rt_attack_s=0.16\n"
         "rt_release_s=0.26\n"
         "lt_attack_s=0.06\n"
         "lt_release_s=0.12\n"
         "\n"
         "[output]\n"
         "mix_mode=overlay\n"
         "output_hz=80\n"
         "log_hz=1\n";
}
} // namespace

Config load(const std::wstring& path) {
    write_defaults(path);
    Config c;
    c.enabled = geti(path, L"general", L"enabled", 1) != 0;
    c.test_mode = geti(path, L"general", L"test_mode", 0) != 0;
    c.master_gain = getf(path, L"general", L"master_gain", c.master_gain);

    c.brake_gain = getf(path, L"left_trigger", L"brake_gain", c.brake_gain);
    c.abs_freq_hz = getf(path, L"left_trigger", L"abs_freq_hz", c.abs_freq_hz);
    c.abs_min_brake = getf(path, L"left_trigger", L"abs_min_brake", c.abs_min_brake);
    c.abs_gain = getf(path, L"left_trigger", L"abs_gain", c.abs_gain);
    c.abs_min_decel = getf(path, L"left_trigger", L"abs_min_decel", c.abs_min_decel);
    c.abs_min_slip_deg = getf(path, L"left_trigger", L"abs_min_slip_deg", c.abs_min_slip_deg);

    c.launch_min_throttle = getf(path, L"right_trigger", L"launch_min_throttle", c.launch_min_throttle);
    c.launch_gain = getf(path, L"right_trigger", L"launch_gain", c.launch_gain);
    c.launch_min_speed = getf(path, L"right_trigger", L"launch_min_speed", c.launch_min_speed);
    c.launch_max_speed = getf(path, L"right_trigger", L"launch_max_speed", c.launch_max_speed);
    c.drift_min_angle = getf(path, L"right_trigger", L"drift_min_angle", c.drift_min_angle);
    c.drift_gain = getf(path, L"right_trigger", L"drift_gain", c.drift_gain);
    c.drift_min_speed = getf(path, L"right_trigger", L"drift_min_speed", c.drift_min_speed);
    c.shift_gain = getf(path, L"right_trigger", L"shift_gain", c.shift_gain);

    c.damage_gain = getf(path, L"shared", L"damage_gain", c.damage_gain);
    c.impact_gain = getf(path, L"shared", L"impact_gain", c.impact_gain);
    c.landing_gain = getf(path, L"shared", L"landing_gain", c.landing_gain);
    c.motor_floor = getf(path, L"shared", L"motor_floor", c.motor_floor);
    c.max_trigger = getf(path, L"shared", L"max_trigger", c.max_trigger);
    c.trigger_to_grip_gain = getf(path, L"shared", L"trigger_to_grip_gain", c.trigger_to_grip_gain);
    c.grip_to_trigger_gain = getf(path, L"shared", L"grip_to_trigger_gain", c.grip_to_trigger_gain);

    c.slip_source = getstr(path, L"wheel", L"slip_source", c.slip_source.c_str());
    c.wheel_drive_gain = getf(path, L"wheel", L"drive_gain", c.wheel_drive_gain);
    c.wheel_lateral_gain = getf(path, L"wheel", L"lateral_gain", c.wheel_lateral_gain);
    c.wheel_abs_gain = getf(path, L"wheel", L"abs_gain", c.wheel_abs_gain);
    c.wheel_drive_onset = getf(path, L"wheel", L"drive_onset", c.wheel_drive_onset);
    c.wheel_drive_full = getf(path, L"wheel", L"drive_full", c.wheel_drive_full);
    c.wheel_brake_onset = getf(path, L"wheel", L"brake_onset", c.wheel_brake_onset);
    c.wheel_brake_full = getf(path, L"wheel", L"brake_full", c.wheel_brake_full);
    c.wheel_lateral_onset = getf(path, L"wheel", L"lateral_onset", c.wheel_lateral_onset);
    c.wheel_lateral_full = getf(path, L"wheel", L"lateral_full", c.wheel_lateral_full);
    c.wheel_rt_attack_s = getf(path, L"wheel", L"rt_attack_s", c.wheel_rt_attack_s);
    c.wheel_rt_release_s = getf(path, L"wheel", L"rt_release_s", c.wheel_rt_release_s);
    c.wheel_lt_attack_s = getf(path, L"wheel", L"lt_attack_s", c.wheel_lt_attack_s);
    c.wheel_lt_release_s = getf(path, L"wheel", L"lt_release_s", c.wheel_lt_release_s);

    c.mix_mode = get_mix_mode(path);
    c.output_hz = geti(path, L"output", L"output_hz", c.output_hz);
    c.log_hz = geti(path, L"output", L"log_hz", c.log_hz);
    sanitize(c);
    return c;
}
} // namespace it_config
