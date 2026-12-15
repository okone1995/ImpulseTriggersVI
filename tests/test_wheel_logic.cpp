// Offline tests for wheel decoding/classification (no game required).
#include "wheel_logic.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace it_wheel;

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

void put_f32(std::uint8_t* p, float v) { std::memcpy(p, &v, 4); }
void put_u32(std::uint8_t* p, std::uint32_t v) { std::memcpy(p, &v, 4); }

struct RawWheel {
    std::uint8_t header[0x20]{};
    std::uint8_t slip[0x40]{};
    std::uint8_t metadata[0x40]{};
    float radius = 0.35f;
    std::uint32_t contact = 4;
    std::uint64_t address = 0x1000;
};

WheelSample decode(const RawWheel& r) {
    WheelSample out;
    decode_wheel_raw(r.header, r.slip, r.metadata, r.radius, r.contact, r.address, out);
    return out;
}

RawWheel make_wheel(float omega, float long_slip, float lat_slip,
                    float longitudinal, float lateral, bool driven = true) {
    RawWheel r;
    put_f32(r.header + 0x14, omega);
    put_f32(r.slip + 0x00, lat_slip);
    put_f32(r.slip + 0x04, long_slip);
    put_f32(r.slip + 0x30, lateral);
    put_f32(r.slip + 0x34, longitudinal);
    put_u32(r.metadata + 0x38, driven ? 0x10u : 0x00u);
    return r;
}
} // namespace

int main() {
    // Rolling: omega 50, r 0.35 -> rolling 17.5; road 17.5 -> slip 0.
    {
        const auto w = decode(make_wheel(50.0f, 0.0f, 0.0f, 17.5f, 0.0f));
        check(w.valid && w.consistent, "rolling decode valid/consistent");
        check(std::fabs(w.rolling_mps - 17.5f) < 1e-4f, "rolling speed = omega * radius");
        check(classify_wheel(w, 0.5f, 0.0f, WheelEvent::None) == WheelEvent::Rolling, "rolling classify");
    }

    // Wheelspin: omega 80, r 0.35 -> 28; road 10; slip 1.8; driven.
    {
        const auto w = decode(make_wheel(80.0f, 1.8f, 0.0f, 10.0f, 0.0f));
        check(w.valid && w.consistent, "wheelspin decode valid/consistent");
        check(w.driven && w.travel_slip > 1.0f, "wheelspin driven + positive travel slip");
        check(classify_wheel(w, 1.0f, 0.0f, WheelEvent::None) == WheelEvent::Wheelspin, "wheelspin classify");
        check(w.drive_slip01 > 0.99f && w.brake_slip01 == 0.0f, "wheelspin severity");
    }

    // Lock-up: omega 1, r 0.35 -> 0.35; road 20; slip -0.9825; brake.
    {
        const auto w = decode(make_wheel(1.0f, -0.9825f, 0.0f, 20.0f, 0.0f));
        check(w.valid && w.consistent, "lockup decode valid/consistent");
        check(w.travel_slip < -0.9f, "lockup negative travel slip");
        check(classify_wheel(w, 0.0f, 1.0f, WheelEvent::None) == WheelEvent::LockUp, "lockup classify");
        check(w.brake_slip01 > 0.9f, "lockup brake severity");
    }

    // Braking slip (not lock): omega 15 -> 5.25; road 10; slip -0.475.
    {
        const auto w = decode(make_wheel(15.0f, -0.475f, 0.0f, 10.0f, 0.0f));
        check(w.valid && w.consistent, "braking slip decode valid/consistent");
        check(classify_wheel(w, 0.0f, 1.0f, WheelEvent::None) == WheelEvent::BrakingSlip, "braking slip classify");
    }

    // Reverse wheelspin: longitudinal/omega negative.
    {
        const auto w = decode(make_wheel(-80.0f, -1.8f, 0.0f, -10.0f, 0.0f));
        check(w.valid && w.consistent, "reverse wheelspin decode valid/consistent");
        check(w.travel_slip > 1.0f, "reverse wheelspin travel slip positive");
        check(classify_wheel(w, 1.0f, 0.0f, WheelEvent::None) == WheelEvent::Wheelspin, "reverse wheelspin classify");
    }

    // Inconsistent slip value.
    {
        const auto w = decode(make_wheel(50.0f, 5.0f, 0.0f, 10.0f, 0.0f));
        check(w.valid && !w.consistent, "inconsistent sample flagged");
        check(classify_wheel(w, 1.0f, 0.0f, WheelEvent::None) == WheelEvent::Inconsistent, "inconsistent classify");
    }

    // Airborne.
    {
        RawWheel r = make_wheel(50.0f, 0.0f, 0.0f, 17.5f, 0.0f);
        r.contact = 0;
        const auto w = decode(r);
        check(classify_wheel(w, 1.0f, 0.0f, WheelEvent::None) == WheelEvent::Airborne, "airborne classify");
    }

    // Stationary.
    {
        const auto w = decode(make_wheel(0.0f, 0.0f, 0.0f, 0.0f, 0.0f));
        check(w.valid, "stationary decode valid");
        check(classify_wheel(w, 0.0f, 0.0f, WheelEvent::None) == WheelEvent::Stationary, "stationary classify");
    }

    // Invalid bounds.
    {
        RawWheel r = make_wheel(50.0f, 0.0f, 0.0f, 17.5f, 0.0f);
        r.radius = 5.0f;
        check(!decode(r).valid, "radius out of bounds rejected");
        r = make_wheel(50.0f, 0.0f, 0.0f, 17.5f, 0.0f);
        r.contact = 20;
        check(!decode(r).valid, "contact out of bounds rejected");
        r = make_wheel(50.0f, 0.0f, 0.0f, 17.5f, 0.0f);
        put_f32(r.header + 0x14, NAN);
        check(!decode(r).valid, "non-finite omega rejected");
    }

    // SlipDetector needs repeated evidence and clears on rolling.
    {
        WheelSample w = decode(make_wheel(80.0f, 1.8f, 0.0f, 10.0f, 0.0f));
        SlipDetector detector;
        WheelSample arr[1] = {w};
        detector.update(1234, 0.00f, arr, 1, 1.0f, 0.0f);
        check(arr[0].event == WheelEvent::None, "detector does not confirm on first sample");
        detector.update(1234, 0.10f, arr, 1, 1.0f, 0.0f);
        check(arr[0].event == WheelEvent::Wheelspin, "detector confirms wheelspin after evidence");
        WheelSample rolling = decode(make_wheel(50.0f, 0.0f, 0.0f, 17.5f, 0.0f));
        arr[0] = rolling;
        detector.update(1234, 0.20f, arr, 1, 1.0f, 0.0f);
        check(arr[0].event == WheelEvent::None, "detector clears on rolling");
    }

    std::printf("\n%s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
