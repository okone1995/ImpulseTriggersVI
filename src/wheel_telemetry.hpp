// Read-only wheel telemetry for GTA VI 1.0.2.1 (larp / DelusionFix).
// Layout, signature checks and safety bounds are adapted from DriveLab
// (MIT License, Copyright (c) 2026 DriveLab contributors): gauge_telemetry.py
// and wheel_slip.py. No game memory is written.

#pragma once

#include "wheel_logic.hpp"

#include <cstdint>
#include <string>

namespace it_wheel {

bool initialize(std::uintptr_t image_base, std::string& detail);
bool ready() noexcept;
bool has_wheel_support() noexcept;
bool has_drivetrain_support() noexcept;
bool is_paused() noexcept;
VehicleMemSnapshot sample() noexcept;
const std::string& last_error();

} // namespace it_wheel
