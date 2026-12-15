// Offline tests for the haptics engine (no game required).
#include "haptics.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace {
int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    } else {
        std::printf("ok:   %s\n", what);
    }
}

it_haptics::Sample sample(std::uint64_t now_ms, float speed, float vf, float vl,
                          float throttle, float brake, bool airborne = false) {
    it_haptics::Sample s;
    s.valid = true;
    s.now_ms = now_ms;
    s.speed = speed;
    s.local_y = vf;
    s.local_x = vl;
    s.local_z = 0.0f;
    s.throttle = throttle;
    s.brake = brake;
    s.airborne = airborne;
    s.engine_health = 1.0f;
    return s;
}
} // namespace

int main() {
    it_config::Config c;

    // Launch traction: full throttle, speed 1 -> 6 in 16 ms.
    {
        it_haptics::reset();
        auto m = it_haptics::update(sample(0, 1, 1, 0, 1, 0), c);
        check(m.lt == 0 && m.rt == 0, "launch: first sample initializes");
        m = it_haptics::update(sample(16, 6, 6, 0, 1, 0), c);
        check(m.rt > 0.35f && m.rt <= 0.5f, "launch: right trigger traction pulse");
        check(m.lt == 0.0f, "launch: left trigger quiet");
    }

    // Base braking at speed with no deceleration/slip.
    {
        it_haptics::reset();
        (void)it_haptics::update(sample(0, 20, 20, 0, 0, 1), c);
        const auto m = it_haptics::update(sample(16, 20, 20, 0, 0, 1), c);
        check(std::fabs(m.lt - 0.14f) < 0.01f, "brake: base left trigger ~0.14");
        check(m.rt == 0.0f, "brake: right trigger quiet");
    }

    // ABS: hard deceleration with full brake.
    {
        it_haptics::reset();
        (void)it_haptics::update(sample(0, 20, 20, 0, 0, 1), c);
        const auto m = it_haptics::update(sample(16, 19.8f, 19.8f, 0, 0, 1), c);
        check(m.lt > 0.20f, "abs: left trigger pulse above base");
        check(m.rt == 0.0f, "abs: right trigger quiet");
    }

    // Drift: lateral velocity 5 at 10 m/s forward.
    {
        it_haptics::reset();
        (void)it_haptics::update(sample(0, 10, 10, 0, 1, 0), c);
        const auto m = it_haptics::update(sample(16, 10, 10, 5, 1, 0), c);
        check(m.rt > 0.20f, "drift: right trigger ramps with slip angle");
    }

    // Upshift from estimated gear 1 to 2 at 5 m/s.
    {
        it_haptics::reset();
        (void)it_haptics::update(sample(0, 4.9f, 4.9f, 0, 0.5f, 0), c);
        const auto m = it_haptics::update(sample(16, 5.1f, 5.1f, 0, 0.5f, 0), c);
        check(m.rt > 0.10f && m.rt < 0.30f, "shift: short right trigger pulse");
    }

    // Airborne: no traction/ABS/drift vibes.
    {
        it_haptics::reset();
        (void)it_haptics::update(sample(0, 20, 20, 0, 1, 1, true), c);
        const auto m = it_haptics::update(sample(16, 20, 20, 0, 1, 1, true), c);
        check(m.lt == 0.0f && m.rt == 0.0f, "airborne: grip effects suppressed");
    }

    // Collision: speed drops 20 -> 10 in one tick.
    {
        it_haptics::reset();
        (void)it_haptics::update(sample(0, 20, 20, 0, 0, 0), c);
        const auto m = it_haptics::update(sample(16, 10, 10, 0, 0, 0), c);
        check(m.lt > 0.20f && m.rt > 0.20f, "impact: both triggers pulse");
    }

    // Disabled config.
    {
        it_config::Config off;
        off.enabled = false;
        it_haptics::reset();
        (void)it_haptics::update(sample(0, 10, 10, 0, 1, 0), off);
        const auto m = it_haptics::update(sample(16, 10, 10, 0, 1, 0), off);
        check(m.lt == 0.0f && m.rt == 0.0f, "disabled: no output");
    }

    // Invalid sample.
    {
        it_haptics::reset();
        it_haptics::Sample bad;
        bad.valid = false;
        const auto m = it_haptics::update(bad, c);
        check(m.lt == 0.0f && m.rt == 0.0f, "invalid sample: no output");
    }

    std::printf("\n%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
