#include "xinput_input.hpp"

#include <windows.h>
#include <atomic>
#include <mutex>

namespace it_xinput {
namespace {
struct XInputGamepad {
    std::uint16_t buttons;
    std::uint8_t left_trigger;
    std::uint8_t right_trigger;
    std::int16_t thumb_lx;
    std::int16_t thumb_ly;
    std::int16_t thumb_rx;
    std::int16_t thumb_ry;
};
struct XInputState {
    std::uint32_t packet_number;
    XInputGamepad gamepad;
};
using GetStateFn = std::uint32_t(__cdecl*)(std::uint32_t, XInputState*);

std::mutex g_mutex;
GetStateFn g_get_state = nullptr;
std::atomic<std::uint32_t> g_slot{0};

GetStateFn resolve() {
    if (g_get_state) return g_get_state;
    for (const wchar_t* name : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
        HMODULE lib = LoadLibraryW(name);
        if (!lib) continue;
        auto fn = reinterpret_cast<GetStateFn>(GetProcAddress(lib, "XInputGetState"));
        if (fn) {
            g_get_state = fn;
            return fn;
        }
    }
    return nullptr;
}
} // namespace

int abs_stick(std::int16_t v) {
    const int n = static_cast<int>(v);
    return n < 0 ? -n : n;
}

bool has_activity(const XInputGamepad& pad) {
    return pad.left_trigger > 0 || pad.right_trigger > 0 || pad.buttons != 0 ||
           abs_stick(pad.thumb_lx) > 8000 || abs_stick(pad.thumb_ly) > 8000 ||
           abs_stick(pad.thumb_rx) > 8000 || abs_stick(pad.thumb_ry) > 8000;
}

int activity_score(const XInputGamepad& pad) {
    return 2 * (static_cast<int>(pad.left_trigger) + static_cast<int>(pad.right_trigger)) +
           (pad.buttons ? 64 : 0) +
           (abs_stick(pad.thumb_lx) + abs_stick(pad.thumb_ly) +
            abs_stick(pad.thumb_rx) + abs_stick(pad.thumb_ry)) / 1024;
}

bool read(std::uint8_t& lt, std::uint8_t& rt, std::uint32_t& slot) {
    std::lock_guard lock(g_mutex);
    const auto fn = resolve();
    if (!fn) return false;

    // Several pads can be connected at once (e.g. a 360 pad in slot 0 and the
    // pad the player is actually using in slot 1). Keep following the pad
    // that showed activity instead of blindly reading the first valid slot.
    XInputState states[4]{};
    bool valid[4]{};
    for (std::uint32_t i = 0; i < 4; ++i) {
        valid[i] = fn(i, &states[i]) == 0;
    }

    const std::uint32_t last = g_slot.load();
    std::uint32_t chosen = 4;
    if (valid[last] && has_activity(states[last].gamepad)) {
        chosen = last;
    } else {
        int best_score = 0;
        for (std::uint32_t i = 0; i < 4; ++i) {
            if (!valid[i] || !has_activity(states[i].gamepad)) continue;
            const int score = activity_score(states[i].gamepad);
            if (chosen == 4 || score > best_score) {
                chosen = i;
                best_score = score;
            }
        }
        if (chosen == 4 && valid[last]) chosen = last;
        if (chosen == 4) {
            for (std::uint32_t i = 0; i < 4; ++i) {
                if (valid[i]) {
                    chosen = i;
                    break;
                }
            }
        }
    }

    if (chosen == 4) return false;
    g_slot.store(chosen);
    lt = states[chosen].gamepad.left_trigger;
    rt = states[chosen].gamepad.right_trigger;
    slot = chosen;
    return true;
}
} // namespace it_xinput
