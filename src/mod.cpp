// ImpulseTriggersVI: Xbox impulse-trigger haptics for GTA VI under larp.
// Loaded as mods\ImpulseTriggersVI.dll.
//
// Data path:
//   native invoker (UpdateAll hook) -> telemetry + haptics -> atomics
//   SDL_RumbleGamepad hook -> captured grip rumble
//   output thread (80 Hz) -> Windows.GameInput four-motor rumble

#include "config.hpp"
#include "gameinput_output.hpp"
#include "haptics.hpp"
#include "log.hpp"
#include "native_ids.hpp"
#include "native_invoker.hpp"
#include "sdl_hook.hpp"
#include "wheel_telemetry.hpp"
#include "xinput_input.hpp"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>

using native_invoker::Entity;

namespace {
HMODULE g_module = nullptr;
std::atomic<bool> g_stopping{false};
std::atomic<float> g_motor_lt{0.0f};
std::atomic<float> g_motor_rt{0.0f};
std::atomic<float> g_input_lt{0.0f};
std::atomic<float> g_input_rt{0.0f};
std::atomic<bool> g_game_paused{false};
std::mutex g_config_mutex;
it_config::Config g_config;
std::wstring g_directory;
std::wstring g_config_path;
FILETIME g_config_ft{};
bool g_config_ft_valid = false;
std::atomic<bool> g_test_mode{false};
std::uint64_t g_last_log_ms = 0;
std::uint64_t g_last_hid_log_ms = 0;
std::mutex g_wheel_mutex;
it_haptics::WheelFeedback g_published_wheel;
std::uint64_t g_published_wheel_ms = 0;

it_config::Config config_snapshot() {
    std::lock_guard lock(g_config_mutex);
    return g_config;
}

bool reload_config_if_changed() {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(g_config_path.c_str(), GetFileExInfoStandard, &data)) return false;
    {
        std::lock_guard lock(g_config_mutex);
        if (g_config_ft_valid && CompareFileTime(&data.ftLastWriteTime, &g_config_ft) == 0) return false;
    }
    auto loaded = it_config::load(g_config_path);
    {
        std::lock_guard lock(g_config_mutex);
        g_config = loaded;
        g_config_ft = data.ftLastWriteTime;
        g_config_ft_valid = true;
    }
    g_test_mode.store(loaded.test_mode);
    return true;
}

const char* mix_mode_name(it_config::MixMode mode) {
    switch (mode) {
        case it_config::MixMode::Native: return "native";
        case it_config::MixMode::Replace: return "replace";
        case it_config::MixMode::Off: return "off";
        case it_config::MixMode::Overlay:
        default: return "overlay";
    }
}

std::wstring module_directory() {
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(g_module, path, MAX_PATH)) return L".";
    std::wstring s(path);
    const auto slash = s.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : s.substr(0, slash);
}

void on_script_tick() {
    g_input_lt.store(0.0f, std::memory_order_relaxed);
    g_input_rt.store(0.0f, std::memory_order_relaxed);
    const auto cfg = config_snapshot();
    if (!cfg.enabled) {
        g_motor_lt.store(0.0f);
        g_motor_rt.store(0.0f);
        return;
    }

    // The pause/map menu still ticks the script hook, and LT/RT are used to
    // zoom the map. Do not treat those UI inputs as brake/throttle while the
    // game is paused; the wheel worker publishes the pause flag.
    if (g_game_paused.load(std::memory_order_relaxed)) {
        it_haptics::reset();
        g_motor_lt.store(0.0f);
        g_motor_rt.store(0.0f);
        return;
    }

    const auto ped = native_invoker::invoke<Entity>(it_native::PLAYER_PED_ID);
    if (!ped.IsValid()) {
        it_haptics::reset();
        g_motor_lt.store(0.0f);
        g_motor_rt.store(0.0f);
        return;
    }

    const auto vehicle = native_invoker::invoke<Entity>(it_native::GET_VEHICLE_PED_IS_IN, ped, false);
    it_haptics::Sample sample{};
    sample.now_ms = GetTickCount64();

    if (vehicle.IsValid()) {
        sample.valid = true;
        sample.speed = native_invoker::invoke<float>(it_native::GET_ENTITY_SPEED, vehicle);
        sample.airborne = native_invoker::invoke<bool>(it_native::IS_ENTITY_IN_AIR, vehicle);
        sample.engine_health = native_invoker::invoke<float>(it_native::GET_VEHICLE_ENGINE_HEALTH, vehicle);
        const auto vel = native_invoker::invoke<it_math::Vector3>(it_native::GET_ENTITY_SPEED_VECTOR, vehicle, true);
        sample.local_x = vel.x;
        sample.local_y = vel.y;
        sample.local_z = vel.z;

        std::uint8_t lt = 0, rt = 0;
        std::uint32_t slot = 0;
        if (it_xinput::read(lt, rt, slot)) {
            sample.brake = static_cast<float>(lt) / 255.0f;
            sample.throttle = static_cast<float>(rt) / 255.0f;
            g_input_lt.store(sample.brake, std::memory_order_relaxed);
            g_input_rt.store(sample.throttle, std::memory_order_relaxed);
        }
    }

    if (sample.valid) {
        std::lock_guard lock(g_wheel_mutex);
        if (g_published_wheel_ms && sample.now_ms - g_published_wheel_ms <= 150) {
            sample.wheel = g_published_wheel;
        } else {
            sample.wheel = {};
        }
    } else {
        sample.wheel = {};
    }

    const auto motors = it_haptics::update(sample, cfg);
    g_motor_lt.store(motors.lt);
    g_motor_rt.store(motors.rt);

    if (sample.now_ms - g_last_log_ms >= 1000) {
        g_last_log_ms = sample.now_ms;
        const auto sd = it_sdl::stats();
        if (sample.valid) {
            char line[1024]{};
            std::snprintf(line, sizeof(line),
                          "VEH speed=%.2f air=%d health=%.2f throttle=%.2f brake=%.2f "
                          "localVel=(%.2f,%.2f,%.2f) motors=(%.2f,%.2f) "
                          "sdl_calls=%llu lastGrip=(%u,%u) trig_calls=%llu lastTrig=(%u,%u) "
                          "wheel=(v=%d spin=%d lock=%d d=%.2f b=%.2f lat=%.2f)",
                          sample.speed, sample.airborne ? 1 : 0, sample.engine_health,
                          sample.throttle, sample.brake,
                          sample.local_x, sample.local_y, sample.local_z,
                          motors.lt, motors.rt,
                          static_cast<unsigned long long>(sd.rumble_calls), sd.last_low, sd.last_high,
                          static_cast<unsigned long long>(sd.trigger_calls), sd.last_lt, sd.last_rt,
                          sample.wheel.valid ? 1 : 0, sample.wheel.wheelspin ? 1 : 0,
                          sample.wheel.lockup ? 1 : 0, sample.wheel.drive_slip01,
                          sample.wheel.brake_slip01, sample.wheel.lateral_slip);
            it_log::write(line);
        } else {
            std::uint32_t weapon = 0;
            const bool has = native_invoker::invoke<bool>(
                it_native::GET_CURRENT_PED_WEAPON, ped, &weapon, false);
            char line[384]{};
            std::snprintf(line, sizeof(line),
                          "FOOT weapon=0x%08X has=%d motors=(0,0) sdl_calls=%llu lastGrip=(%u,%u)",
                          weapon, has ? 1 : 0,
                          static_cast<unsigned long long>(sd.rumble_calls), sd.last_low, sd.last_high);
            it_log::write(line);
        }
    }
}

void wheel_loop() {
    it_wheel::SlipDetector detector;
    std::uint64_t last_log = 0;
    std::uint64_t last_invalid_log = 0;
    while (!g_stopping.load()) {
        if (!it_wheel::ready() || !it_wheel::has_wheel_support()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }
        const auto t0 = std::chrono::steady_clock::now();
        auto snap = it_wheel::sample();
        g_game_paused.store(snap.paused, std::memory_order_relaxed);
        const auto sample_us = std::chrono::duration_cast<std::chrono::microseconds>(
                                   std::chrono::steady_clock::now() - t0)
                                   .count();
        const auto now_ms = GetTickCount64();

        it_haptics::WheelFeedback fb;
        if (snap.vehicle_valid && snap.has_wheels) {
            std::uint8_t lt = 0, rt = 0;
            std::uint32_t slot = 0;
            float throttle = 0.0f, brake = 0.0f;
            if (it_xinput::read(lt, rt, slot)) {
                brake = static_cast<float>(lt) / 255.0f;
                throttle = static_cast<float>(rt) / 255.0f;
            }
            detector.update(snap.vehicle_handle, static_cast<float>(now_ms) / 1000.0f,
                            snap.wheels, snap.wheel_count, throttle, brake);
            fb.valid = true;
            float drive_sum = 0.0f;
            int drive_count = 0;
            float brake_max = 0.0f;
            float lat_sum = 0.0f;
            int lat_count = 0;
            for (int i = 0; i < snap.wheel_count; ++i) {
                const auto& w = snap.wheels[i];
                if (w.contact_count == 0 || !w.consistent) continue;
                if (w.event == it_wheel::WheelEvent::Wheelspin) fb.wheelspin = true;
                if (w.event == it_wheel::WheelEvent::BrakingSlip ||
                    w.event == it_wheel::WheelEvent::LockUp) {
                    fb.lockup = fb.lockup || w.event == it_wheel::WheelEvent::LockUp;
                    brake_max = std::max(brake_max, w.brake_slip01);
                }
                if (w.driven) {
                    drive_sum += w.drive_slip01;
                    ++drive_count;
                    lat_sum += std::fabs(w.native_lat_slip);
                    ++lat_count;
                }
            }
            fb.drive_slip01 = fb.wheelspin && drive_count > 0 ? drive_sum / drive_count : 0.0f;
            fb.brake_slip01 = brake_max;
            fb.lateral_slip = lat_count > 0 ? lat_sum / lat_count : 0.0f;
        } else {
            detector.reset();
        }

        {
            std::lock_guard lock(g_wheel_mutex);
            g_published_wheel = fb;
            g_published_wheel_ms = now_ms;
        }

        if (now_ms - last_log >= 1000) {
            last_log = now_ms;
            if (snap.paused) {
                if (now_ms - last_invalid_log >= 5000) {
                    last_invalid_log = now_ms;
                    it_log::write("WHEEL paused");
                }
            } else if (snap.vehicle_valid && snap.has_wheels) {
                std::string line = "WHEEL n=" + std::to_string(snap.wheel_count) +
                                   " veh=" + std::to_string(snap.vehicle_handle) +
                                   " sample_us=" + std::to_string(sample_us) +
                                   " fb=(spin=" + std::to_string(fb.wheelspin ? 1 : 0) +
                                   " lock=" + std::to_string(fb.lockup ? 1 : 0) +
                                   " d=" + std::to_string(fb.drive_slip01) +
                                   " b=" + std::to_string(fb.brake_slip01) + ")";
                for (int i = 0; i < snap.wheel_count; ++i) {
                    const auto& w = snap.wheels[i];
                    char buf[256]{};
                    std::snprintf(buf, sizeof(buf),
                                  " w%d(driven=%d contact=%u omega=%.1f radius=%.3f rolling=%.1f "
                                  "long=%.1f lat=%.1f longSlip=%.3f latSlip=%.3f travel=%.3f "
                                  "err=%.3f consistent=%d driveSlip=%.2f brakeSlip=%.2f ev=%s)",
                                  i, w.driven ? 1 : 0, w.contact_count, w.omega_rad_s, w.radius_m,
                                  w.rolling_mps, w.longitudinal_mps, w.lateral_mps,
                                  w.native_long_slip, w.native_lat_slip, w.travel_slip,
                                  w.consistency_error, w.consistent ? 1 : 0,
                                  w.drive_slip01, w.brake_slip01, it_wheel::event_name(w.event));
                    line += buf;
                }
                it_log::write(line);
            } else {
                const auto& err = it_wheel::last_error();
                if (err != "no player vehicle" && now_ms - last_invalid_log >= 5000) {
                    last_invalid_log = now_ms;
                    it_log::write("WHEEL invalid: " + err);
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }
    std::lock_guard lock(g_wheel_mutex);
    g_published_wheel = {};
    g_published_wheel_ms = 0;
}

void output_loop() {
    const auto startup_cfg = config_snapshot();
    auto last_acquire = std::chrono::steady_clock::time_point{};
    std::uint64_t last_test_log = 0;
    std::string detail;
    bool passthrough = false;
    it_config::MixMode last_mode = startup_cfg.mix_mode;

    while (!g_stopping.load()) {
        const auto cfg = config_snapshot();
        const int hz = cfg.output_hz > 0 ? cfg.output_hz : 80;
        const auto period = std::chrono::milliseconds(1000 / hz);
        if (cfg.mix_mode != last_mode) {
            last_mode = cfg.mix_mode;
            it_log::write(std::string("mix_mode: ") + mix_mode_name(cfg.mix_mode));
        }
        const bool want_passthrough =
            cfg.mix_mode == it_config::MixMode::Off && !g_test_mode.load();
        if (want_passthrough != passthrough) {
            passthrough = want_passthrough;
            it_sdl::set_passthrough(passthrough);
            if (passthrough) it_gameinput::send(0.0f, 0.0f, 0.0f, 0.0f);
        }
        if (passthrough) {
            std::this_thread::sleep_for(period);
            continue;
        }

        if (!it_gameinput::ready()) {
            const auto now = std::chrono::steady_clock::now();
            if (now - last_acquire > std::chrono::seconds(2)) {
                last_acquire = now;
                if (it_gameinput::acquire(detail)) {
                    it_log::write("GameInput: " + detail);
                } else {
                    const auto now_ms = GetTickCount64();
                    if (now_ms - g_last_hid_log_ms >= 5000) {
                        g_last_hid_log_ms = now_ms;
                        it_log::write("GameInput: " + detail);
                    }
                }
            }
            if (!it_gameinput::ready()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
                continue;
            }
        }

        float lt = 0.0f;
        float rt = 0.0f;
        float low = 0.0f;
        float high = 0.0f;

        if (g_test_mode.load()) {
            const std::uint64_t phase = GetTickCount64() % 12000;
            if (phase < 2000) {
                lt = 1.0f;
            } else if (phase < 4000) {
                rt = 1.0f;
            } else if (phase < 6000) {
                lt = 1.0f;
                rt = 1.0f;
            } else if (phase < 8000) {
                low = 0.5f;
                high = 0.5f;
            } else if (phase < 10000) {
                lt = 1.0f;
                rt = 1.0f;
                low = 1.0f;
                high = 1.0f;
            }
            const auto now = GetTickCount64();
            if (now - last_test_log >= 1000) {
                last_test_log = now;
                it_log::write("TEST phase=" + std::to_string(phase) +
                              " low=" + std::to_string(low) +
                              " high=" + std::to_string(high) +
                              " lt=" + std::to_string(lt) +
                              " rt=" + std::to_string(rt));
            }
        } else {
            const auto grip = it_sdl::grip();
            const auto game_trig = it_sdl::game_triggers();
            switch (cfg.mix_mode) {
                case it_config::MixMode::Native:
                    low = grip.low;
                    high = grip.high;
                    lt = game_trig.lt;
                    rt = game_trig.rt;
                    break;
                case it_config::MixMode::Replace:
                    low = 0.0f;
                    high = 0.0f;
                    lt = g_motor_lt.load();
                    rt = g_motor_rt.load();
                    break;
                case it_config::MixMode::Overlay:
                default:
                    low = grip.low;
                    high = grip.high;
                    lt = std::max(g_motor_lt.load(), game_trig.lt);
                    rt = std::max(g_motor_rt.load(), game_trig.rt);

                    // Optional coupling between the two motor pairs. The
                    // grip level is sampled before trigger-to-grip adds, so
                    // the two gains cannot feed each other in one frame.
                    {
                        const float grip_level = std::max(low, high);
                        const float t2g = std::clamp(cfg.trigger_to_grip_gain, 0.0f, 1.0f);
                        if (t2g > 0.0f) {
                            const float add = t2g * std::max(lt, rt);
                            low = std::max(low, add);
                            high = std::max(high, add);
                        }
                        const float g2t = std::clamp(cfg.grip_to_trigger_gain, 0.0f, 1.0f);
                        if (g2t > 0.0f && grip_level > 0.0f) {
                            const float add = g2t * grip_level;
                            if (g_input_lt.load(std::memory_order_relaxed) > 0.05f) {
                                lt = std::max(lt, add);
                            }
                            if (g_input_rt.load(std::memory_order_relaxed) > 0.05f) {
                                rt = std::max(rt, add);
                            }
                        }
                    }
                    break;
            }
        }

        it_gameinput::send(
            std::clamp(low, 0.0f, 1.0f),
            std::clamp(high, 0.0f, 1.0f),
            std::clamp(lt, 0.0f, 1.0f),
            std::clamp(rt, 0.0f, 1.0f));
        std::this_thread::sleep_for(period);
    }

    it_sdl::set_passthrough(true);
    it_gameinput::send(0.0f, 0.0f, 0.0f, 0.0f);
    it_gameinput::close();
}

void mod_thread() {
    g_directory = module_directory();
    it_log::init(g_directory + L"\\ImpulseTriggersVI.log");
    it_log::write("ImpulseTriggersVI starting");
    g_config_path = g_directory + L"\\ImpulseTriggersVI.ini";
    g_config = it_config::load(g_config_path);
    g_test_mode.store(g_config.test_mode);
    {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (GetFileAttributesExW(g_config_path.c_str(), GetFileExInfoStandard, &data)) {
            g_config_ft = data.ftLastWriteTime;
            g_config_ft_valid = true;
        }
    }
    it_log::write("config: enabled=" + std::to_string(g_config.enabled ? 1 : 0) +
                  " master=" + std::to_string(g_config.master_gain) +
                  " test_mode=" + std::to_string(g_config.test_mode ? 1 : 0) +
                  " mix_mode=" + mix_mode_name(g_config.mix_mode) +
                  " slip_source=" + g_config.slip_source +
                  " abs=" + std::to_string(g_config.abs_freq_hz) + "Hz" +
                  " output=" + std::to_string(g_config.output_hz) + "Hz");

    native_invoker::set_tick(on_script_tick);

    bool native_ready = false;
    bool wheel_initialized = false;
    bool gameinput_ready = false;
    bool sdl_installed = false;
    std::string sdl_detail;

    for (int attempt = 1; attempt <= 300 && !g_stopping.load(); ++attempt) {
        if (!native_ready) {
            if (native_invoker::initialize()) {
                native_ready = true;
                it_log::write("native runtime ready; handlers=" + std::to_string(native_invoker::handler_count()));
            } else if (attempt % 5 == 0) {
                const auto status = native_invoker::status();
                if (!status.empty()) {
                    const int size = WideCharToMultiByte(CP_UTF8, 0, status.c_str(), -1, nullptr, 0, nullptr, nullptr);
                    if (size > 1) {
                        std::string text(static_cast<std::size_t>(size), '\0');
                        WideCharToMultiByte(CP_UTF8, 0, status.c_str(), -1, text.data(), size, nullptr, nullptr);
                        text.resize(static_cast<std::size_t>(size - 1));
                        it_log::write(text);
                    }
                }
            }
        }

        if (native_ready && !wheel_initialized) {
            std::string detail;
            const bool ok = it_wheel::initialize(native_invoker::game_image_base(), detail);
            it_log::write("WHEEL init: " + detail +
                          " (ok=" + std::to_string(ok ? 1 : 0) +
                          " wheel_support=" + std::to_string(it_wheel::has_wheel_support() ? 1 : 0) + ")");
            wheel_initialized = true;
        }

        if (!gameinput_ready) {
            std::string detail;
            if (it_gameinput::init(detail) && it_gameinput::acquire(detail)) {
                gameinput_ready = true;
                it_log::write("GameInput: " + detail);
            } else if (attempt % 5 == 0) {
                it_log::write("GameInput not ready: " + detail);
            }
        }

        if (native_ready && gameinput_ready && !sdl_installed) {
            if (it_sdl::install(sdl_detail)) {
                sdl_installed = true;
                it_log::write("SDL: " + sdl_detail);
            } else if (attempt % 5 == 0) {
                it_log::write("SDL hook not ready: " + sdl_detail);
            }
        }

        if (native_ready && gameinput_ready && sdl_installed) break;
        reload_config_if_changed();
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }

    if (!native_ready || !gameinput_ready || !sdl_installed) {
        it_log::write("mod stays passive (native/gameinput/SDL not all ready); native rumble is untouched");
        while (!g_stopping.load()) {
            reload_config_if_changed();
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        return;
    }

    std::thread wheel(wheel_loop);
    std::thread output(output_loop);
    while (!g_stopping.load()) {
        if (reload_config_if_changed()) {
            const auto cfg = config_snapshot();
            it_log::write("config reloaded: slip_source=" + cfg.slip_source +
                          " test_mode=" + std::to_string(cfg.test_mode ? 1 : 0) +
                          " mix_mode=" + mix_mode_name(cfg.mix_mode) +
                          " master=" + std::to_string(cfg.master_gain));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    it_log::write("ImpulseTriggersVI stopping");
    output.join();
    wheel.join();
    it_sdl::uninstall();
}
} // namespace

// Used by the CNF xinput1_4.dll loader proxy: CNF drives Xbox pad rumble
// through XInputSetState instead of SDL_RumbleGamepad. Capture it with the
// same grip buffer the SDL hook uses; returning 1 tells the proxy to suppress
// the original XInput write so GameInput owns all four motors.
extern "C" __declspec(dllexport) int ImpulseTriggersVI_XInputRumble(
    unsigned short low, unsigned short high, unsigned int duration) {
    return it_sdl::capture_rumble(low, high, duration) ? 1 : 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        std::thread(mod_thread).detach();
    } else if (reason == DLL_PROCESS_DETACH) {
        g_stopping.store(true);
    }
    return TRUE;
}
