#include "config.hpp"

#include <windows.h>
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
    const long v = std::wcstol(buf, &end, 10);
    return end && *end == L'\0' ? static_cast<int>(v) : def;
}

void write_defaults(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    std::ofstream f(std::filesystem::path(path), std::ios::out | std::ios::trunc);
    if (!f) return;
    f << "; ImpulseTriggersVI - Xbox impulse trigger haptics for GTA VI / larp\n"
         "; Values are read at game start. Left trigger = braking, right trigger = traction.\n"
         "[general]\n"
         "enabled=1\n"
         "test_mode=0\n"
         "master_gain=1.0\n"
         "\n"
         "[left_trigger]\n"
         "brake_deadzone=0.0\n"
         "brake_saturation=1.0\n"
         "brake_gamma=1.0\n"
         "brake_gain=0.14\n"
         "abs_freq_hz=15\n"
         "abs_min_brake=0.55\n"
         "abs_gain=0.25\n"
         "abs_min_decel=3.0\n"
         "abs_min_slip_deg=6.0\n"
         "\n"
         "[right_trigger]\n"
         "throttle_deadzone=0.0\n"
         "throttle_saturation=1.0\n"
         "throttle_gamma=1.0\n"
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
         "\n"
         "[output]\n"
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
    c.brake_deadzone = getf(path, L"left_trigger", L"brake_deadzone", c.brake_deadzone);
    c.brake_saturation = getf(path, L"left_trigger", L"brake_saturation", c.brake_saturation);
    c.brake_gamma = getf(path, L"left_trigger", L"brake_gamma", c.brake_gamma);
    c.abs_freq_hz = getf(path, L"left_trigger", L"abs_freq_hz", c.abs_freq_hz);
    c.abs_min_brake = getf(path, L"left_trigger", L"abs_min_brake", c.abs_min_brake);
    c.abs_gain = getf(path, L"left_trigger", L"abs_gain", c.abs_gain);
    c.abs_min_decel = getf(path, L"left_trigger", L"abs_min_decel", c.abs_min_decel);
    c.abs_min_slip_deg = getf(path, L"left_trigger", L"abs_min_slip_deg", c.abs_min_slip_deg);

    c.launch_min_throttle = getf(path, L"right_trigger", L"launch_min_throttle", c.launch_min_throttle);
    c.throttle_deadzone = getf(path, L"right_trigger", L"throttle_deadzone", c.throttle_deadzone);
    c.throttle_saturation = getf(path, L"right_trigger", L"throttle_saturation", c.throttle_saturation);
    c.throttle_gamma = getf(path, L"right_trigger", L"throttle_gamma", c.throttle_gamma);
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

    c.output_hz = geti(path, L"output", L"output_hz", c.output_hz);
    c.log_hz = geti(path, L"output", L"log_hz", c.log_hz);
    return c;
}
} // namespace it_config
