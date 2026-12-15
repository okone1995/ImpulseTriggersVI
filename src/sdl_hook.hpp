#pragma once

#include <cstdint>
#include <string>

namespace it_sdl {
struct Grip {
    float low;
    float high;
};
struct Triggers {
    float lt;
    float rt;
};
struct Stats {
    std::uint64_t rumble_calls;
    std::uint16_t last_low;
    std::uint16_t last_high;
    std::uint64_t trigger_calls;
    std::uint16_t last_lt;
    std::uint16_t last_rt;
};

bool install(std::string& detail);
void uninstall();
bool hooked();
void set_passthrough(bool enabled);
Grip grip();
Triggers game_triggers();
Stats stats();
} // namespace it_sdl
