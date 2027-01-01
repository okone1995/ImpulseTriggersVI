#include "sdl_hook.hpp"
#include "gameinput_output.hpp"

#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cstdint>
#include <limits>
#include <mutex>

namespace it_sdl {
namespace {
using RumbleFn = bool(__cdecl*)(void*, std::uint16_t, std::uint16_t, std::uint32_t);

std::mutex g_mutex;
RumbleFn g_original_rumble = nullptr;
RumbleFn g_original_triggers = nullptr;

std::atomic<std::uint16_t> g_low{0};
std::atomic<std::uint16_t> g_high{0};
std::atomic<std::uint64_t> g_until{0};
std::atomic<std::uint16_t> g_game_lt{0};
std::atomic<std::uint16_t> g_game_rt{0};
std::atomic<std::uint64_t> g_game_until{0};
std::atomic<bool> g_hooked{false};
std::atomic<bool> g_passthrough{false};
std::atomic<std::uint64_t> g_rumble_calls{0};
std::atomic<std::uint16_t> g_last_low{0};
std::atomic<std::uint16_t> g_last_high{0};
std::atomic<std::uint64_t> g_trigger_calls{0};
std::atomic<std::uint16_t> g_last_lt{0};
std::atomic<std::uint16_t> g_last_rt{0};

float scale(std::uint16_t v) {
    return static_cast<float>(v) / 65535.0f;
}

bool capture_impl(std::uint16_t low, std::uint16_t high, std::uint32_t duration) {
    if (g_passthrough.load(std::memory_order_relaxed) || !it_gameinput::ready()) return false;
    g_low.store(low, std::memory_order_relaxed);
    g_high.store(high, std::memory_order_relaxed);
    g_last_low.store(low, std::memory_order_relaxed);
    g_last_high.store(high, std::memory_order_relaxed);
    g_rumble_calls.fetch_add(1, std::memory_order_relaxed);
    if (low == 0 && high == 0) {
        g_until.store(0, std::memory_order_relaxed);
    } else {
        g_until.store(duration ? GetTickCount64() + duration : (std::numeric_limits<std::uint64_t>::max)(),
                      std::memory_order_relaxed);
    }
    return true;
}

bool __cdecl rumble_hook(void* gamepad, std::uint16_t low, std::uint16_t high, std::uint32_t duration) {
    if (!capture_impl(low, high, duration)) {
        return g_original_rumble ? g_original_rumble(gamepad, low, high, duration) : false;
    }
    return true;
}

bool __cdecl triggers_hook(void* gamepad, std::uint16_t lt, std::uint16_t rt, std::uint32_t duration) {
    if (g_passthrough.load(std::memory_order_relaxed) || !it_gameinput::ready()) {
        return g_original_triggers ? g_original_triggers(gamepad, lt, rt, duration) : false;
    }
    g_game_lt.store(lt, std::memory_order_relaxed);
    g_game_rt.store(rt, std::memory_order_relaxed);
    g_last_lt.store(lt, std::memory_order_relaxed);
    g_last_rt.store(rt, std::memory_order_relaxed);
    g_trigger_calls.fetch_add(1, std::memory_order_relaxed);
    if (lt == 0 && rt == 0) {
        g_game_until.store(0, std::memory_order_relaxed);
    } else {
        g_game_until.store(duration ? GetTickCount64() + duration : (std::numeric_limits<std::uint64_t>::max)(),
                           std::memory_order_relaxed);
    }
    return true;
}
} // namespace

bool install(std::string& detail) {
    std::lock_guard lock(g_mutex);
    if (g_hooked.load()) return true;

    HMODULE sdl = GetModuleHandleW(L"SDL3.dll");
    if (!sdl) {
        detail = "SDL3.dll is not loaded yet";
        return false;
    }
    auto target = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_RumbleGamepad"));
    if (!target) {
        detail = "SDL_RumbleGamepad export not found";
        return false;
    }

    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) {
        detail = "MinHook initialize failed";
        return false;
    }

    MH_STATUS status = MH_CreateHook(target, reinterpret_cast<void*>(&rumble_hook),
                                     reinterpret_cast<void**>(&g_original_rumble));
    if (status != MH_OK) {
        detail = "MH_CreateHook(SDL_RumbleGamepad) failed: " + std::to_string(status);
        return false;
    }
    status = MH_EnableHook(target);
    if (status != MH_OK) {
        MH_RemoveHook(target);
        g_original_rumble = nullptr;
        detail = "MH_EnableHook(SDL_RumbleGamepad) failed: " + std::to_string(status);
        return false;
    }

    if (auto triggers = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_RumbleGamepadTriggers"))) {
        if (MH_CreateHook(triggers, reinterpret_cast<void*>(&triggers_hook),
                          reinterpret_cast<void**>(&g_original_triggers)) == MH_OK) {
            MH_EnableHook(triggers);
        }
    }

    g_hooked.store(true);
    detail = "hooked SDL3 SDL_RumbleGamepad";
    return true;
}

void uninstall() {
    std::lock_guard lock(g_mutex);
    if (!g_hooked.exchange(false)) return;
    HMODULE sdl = GetModuleHandleW(L"SDL3.dll");
    if (!sdl) return;
    if (auto target = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_RumbleGamepad"))) {
        MH_DisableHook(target);
        MH_RemoveHook(target);
    }
    if (auto triggers = reinterpret_cast<void*>(GetProcAddress(sdl, "SDL_RumbleGamepadTriggers"))) {
        MH_DisableHook(triggers);
        MH_RemoveHook(triggers);
    }
    g_original_rumble = nullptr;
    g_original_triggers = nullptr;
}

bool hooked() {
    return g_hooked.load();
}

bool capture_rumble(std::uint16_t low, std::uint16_t high, std::uint32_t duration) {
    return capture_impl(low, high, duration);
}

void set_passthrough(bool enabled) {
    const bool changed = g_passthrough.exchange(enabled, std::memory_order_relaxed);
    if (!changed) return;
    // Drop any captured rumble from before the mode switch so a stale
    // long-duration value cannot replay when returning to overlay.
    g_low.store(0, std::memory_order_relaxed);
    g_high.store(0, std::memory_order_relaxed);
    g_until.store(0, std::memory_order_relaxed);
    g_game_lt.store(0, std::memory_order_relaxed);
    g_game_rt.store(0, std::memory_order_relaxed);
    g_game_until.store(0, std::memory_order_relaxed);
}

Grip grip() {
    const auto now = GetTickCount64();
    const auto until = g_until.load(std::memory_order_relaxed);
    if (until != (std::numeric_limits<std::uint64_t>::max)() && now > until) {
        return {0, 0};
    }
    return {scale(g_low.load(std::memory_order_relaxed)), scale(g_high.load(std::memory_order_relaxed))};
}

Triggers game_triggers() {
    const auto now = GetTickCount64();
    const auto until = g_game_until.load(std::memory_order_relaxed);
    if (until != (std::numeric_limits<std::uint64_t>::max)() && now > until) {
        return {0, 0};
    }
    return {scale(g_game_lt.load(std::memory_order_relaxed)), scale(g_game_rt.load(std::memory_order_relaxed))};
}

Stats stats() {
    return {
        g_rumble_calls.load(std::memory_order_relaxed),
        g_last_low.load(std::memory_order_relaxed),
        g_last_high.load(std::memory_order_relaxed),
        g_trigger_calls.load(std::memory_order_relaxed),
        g_last_lt.load(std::memory_order_relaxed),
        g_last_rt.load(std::memory_order_relaxed),
    };
}
} // namespace it_sdl
