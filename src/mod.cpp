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
#include "xinput_input.hpp"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>

using native_invoker::Entity;

namespace {
HMODULE g_module = nullptr;
std::atomic<bool> g_stopping{false};
std::atomic<float> g_motor_lt{0.0f};
std::atomic<float> g_motor_rt{0.0f};
std::mutex g_config_mutex;
it_config::Config g_config;
std::wstring g_directory;
std::wstring g_config_path;
std::filesystem::file_time_type g_config_mtime{};
std::uint64_t g_last_log_ms = 0;
std::uint64_t g_last_hid_log_ms = 0;

it_config::Config config_snapshot() {
    std::lock_guard lock(g_config_mutex);
    return g_config;
}

void store_config(const it_config::Config& config) {
    std::lock_guard lock(g_config_mutex);
    g_config = config;
}

std::string config_summary(const it_config::Config& config) {
    char line[192]{};
    std::snprintf(line, sizeof(line),
                  "enabled=%d master=%.2f test_mode=%d abs=%.1fHz output=%dHz",
                  config.enabled ? 1 : 0, config.master_gain, config.test_mode ? 1 : 0,
                  config.abs_freq_hz, config.output_hz);
    return line;
}

void poll_config() {
    std::error_code ec;
    const auto mtime = std::filesystem::last_write_time(g_config_path, ec);
    if (ec || mtime == g_config_mtime) return;
    g_config_mtime = mtime;
    const auto config = it_config::load(g_config_path);
    store_config(config);
    it_log::write("config reloaded: " + config_summary(config));
}

std::wstring module_directory() {
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(g_module, path, MAX_PATH)) return L".";
    std::wstring s(path);
    const auto slash = s.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : s.substr(0, slash);
}

void on_script_tick() {
    const auto config = config_snapshot();
    if (!config.enabled) {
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
        }
    }

    const auto motors = it_haptics::update(sample, config);
    g_motor_lt.store(motors.lt);
    g_motor_rt.store(motors.rt);

    if (sample.now_ms - g_last_log_ms >= 1000) {
        g_last_log_ms = sample.now_ms;
        const auto sd = it_sdl::stats();
        if (sample.valid) {
            char line[640]{};
            std::snprintf(line, sizeof(line),
                          "VEH speed=%.2f air=%d health=%.2f throttle=%.2f brake=%.2f "
                          "localVel=(%.2f,%.2f,%.2f) motors=(%.2f,%.2f) "
                          "sdl_calls=%llu lastGrip=(%u,%u) trig_calls=%llu lastTrig=(%u,%u)",
                          sample.speed, sample.airborne ? 1 : 0, sample.engine_health,
                          sample.throttle, sample.brake,
                          sample.local_x, sample.local_y, sample.local_z,
                          motors.lt, motors.rt,
                          static_cast<unsigned long long>(sd.rumble_calls), sd.last_low, sd.last_high,
                          static_cast<unsigned long long>(sd.trigger_calls), sd.last_lt, sd.last_rt);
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

void output_loop() {
    auto last_acquire = std::chrono::steady_clock::time_point{};
    std::uint64_t last_test_log = 0;
    std::string detail;

    while (!g_stopping.load()) {
        const auto config = config_snapshot();
        const auto period = std::chrono::milliseconds(1000 / std::clamp(config.output_hz, 20, 240));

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

        if (config.test_mode) {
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
            low = grip.low;
            high = grip.high;
            lt = std::max(g_motor_lt.load(), game_trig.lt);
            rt = std::max(g_motor_rt.load(), game_trig.rt);
        }

        it_gameinput::send(
            std::clamp(low, 0.0f, 1.0f),
            std::clamp(high, 0.0f, 1.0f),
            std::clamp(lt, 0.0f, 1.0f),
            std::clamp(rt, 0.0f, 1.0f));
        std::this_thread::sleep_for(period);
    }

    it_gameinput::send(0.0f, 0.0f, 0.0f, 0.0f);
    it_gameinput::close();
}

void mod_thread() {
    g_directory = module_directory();
    g_config_path = g_directory + L"\\ImpulseTriggersVI.ini";
    it_log::init(g_directory + L"\\ImpulseTriggersVI.log");
    it_log::write("ImpulseTriggersVI starting");
    const auto initial_config = it_config::load(g_config_path);
    store_config(initial_config);
    std::error_code mtime_ec;
    g_config_mtime = std::filesystem::last_write_time(g_config_path, mtime_ec);
    it_log::write("config: " + config_summary(initial_config));

    native_invoker::set_tick(on_script_tick);

    bool native_ready = false;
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
        poll_config();
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }

    if (!native_ready || !gameinput_ready || !sdl_installed) {
        it_log::write("mod stays passive (native/gameinput/SDL not all ready); native rumble is untouched");
        while (!g_stopping.load()) {
            poll_config();
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        return;
    }

    std::thread output(output_loop);
    while (!g_stopping.load()) {
        poll_config();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    it_log::write("ImpulseTriggersVI stopping");
    output.join();
    it_sdl::uninstall();
}
} // namespace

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
