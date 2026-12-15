// Adapted from DriveLab (MIT License, Copyright (c) 2026 DriveLab contributors):
// gauge_telemetry.py VehicleReader and wheel_slip.py WheelReader.
// Read-only: every access goes through process_memory::read (ReadProcessMemory).

#include "wheel_telemetry.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace it_wheel {
namespace {

std::uintptr_t g_base = 0;
bool g_ready = false;
bool g_wheel_support = false;
std::uintptr_t g_descriptors = 0;
std::uintptr_t g_flags_global = 0;
std::uintptr_t g_pause_flag = 0;
std::uintptr_t g_vehicle_width = 0;
std::uintptr_t g_vehicle_mapping = 0;
std::uintptr_t g_vehicle_arrays = 0;
std::string g_error;

bool read_block(std::uintptr_t address, void* dst, std::size_t size, std::string& err) {
    // ReadProcessMemory fails cleanly on a bad address; it also avoids the
    // per-read VirtualQuery pair that made 30 Hz sampling stall the script thread.
    SIZE_T copied = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                           dst, size, &copied) || copied != size) {
        err = "memory read failed";
        return false;
    }
    return true;
}

template <std::size_t N>
bool read_array(std::uintptr_t address, std::array<std::uint8_t, N>& out, std::string& err) {
    return read_block(address, out.data(), out.size(), err);
}

bool read_u8(std::uintptr_t address, std::uint8_t& out, std::string& err) {
    return read_block(address, &out, sizeof(out), err);
}

bool read_u16(std::uintptr_t address, std::uint16_t& out, std::string& err) {
    std::uint8_t b[2]{};
    if (!read_block(address, b, sizeof(b), err)) return false;
    std::memcpy(&out, b, sizeof(out));
    return true;
}

bool read_u32(std::uintptr_t address, std::uint32_t& out, std::string& err) {
    std::uint8_t b[4]{};
    if (!read_block(address, b, sizeof(b), err)) return false;
    std::memcpy(&out, b, sizeof(out));
    return true;
}

bool read_u64(std::uintptr_t address, std::uint64_t& out, std::string& err) {
    std::uint8_t b[8]{};
    if (!read_block(address, b, sizeof(b), err)) return false;
    std::memcpy(&out, b, sizeof(out));
    return true;
}

bool read_f32(std::uintptr_t address, float& out, std::string& err) {
    std::uint8_t b[4]{};
    if (!read_block(address, b, sizeof(b), err)) return false;
    std::memcpy(&out, b, sizeof(out));
    return true;
}

std::string to_hex(const std::uint8_t* bytes, std::size_t count) {
    static constexpr char kNibbles[] = "0123456789abcdef";
    std::string out;
    out.reserve(count * 2);
    for (std::size_t i = 0; i < count; ++i) {
        out.push_back(kNibbles[bytes[i] >> 4]);
        out.push_back(kNibbles[bytes[i] & 0x0f]);
    }
    return out;
}

int hex_nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool verify_signature(std::uintptr_t rva, const char* hex, const char* name, std::string& detail) {
    const std::size_t len = std::strlen(hex);
    if (len == 0 || (len & 1u) != 0) {
        detail = std::string(name) + ": invalid signature text";
        return false;
    }
    const std::size_t n = len / 2;
    std::vector<std::uint8_t> expected(n);
    for (std::size_t i = 0; i < n; ++i) {
        const int hi = hex_nibble(hex[i * 2]);
        const int lo = hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            detail = std::string(name) + ": invalid signature hex";
            return false;
        }
        expected[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    std::array<std::uint8_t, 64> actual{};
    if (n > actual.size()) {
        detail = std::string(name) + ": signature too long";
        return false;
    }
    std::string err;
    if (!read_block(g_base + rva, actual.data(), n, err)) {
        detail = std::string(name) + ": read failed: " + err;
        return false;
    }
    if (std::memcmp(actual.data(), expected.data(), n) != 0) {
        char buf[512]{};
        std::snprintf(buf, sizeof(buf), "%s: mismatch at RVA 0x%llx expected %s got %s",
                      name, static_cast<unsigned long long>(rva), hex,
                      to_hex(actual.data(), n).c_str());
        detail = buf;
        return false;
    }
    return true;
}

bool rip(std::uintptr_t rva, std::size_t length, std::size_t offset,
         std::uintptr_t& target, std::string& err) {
    std::vector<std::uint8_t> raw(length);
    if (!read_block(g_base + rva, raw.data(), raw.size(), err)) return false;
    if (offset + 4 > raw.size()) {
        err = "rip displacement out of range";
        return false;
    }
    std::int32_t disp = 0;
    std::memcpy(&disp, raw.data() + offset, sizeof(disp));
    target = g_base + rva + length + static_cast<std::intptr_t>(disp);
    return true;
}

struct SlotInfo {
    std::uintptr_t address = 0;
    std::uint64_t stride = 0;
};

struct EntityInfo {
    std::uintptr_t entity = 0;
    std::uint32_t actual_handle = 0;
    std::uintptr_t record = 0;
    std::uint64_t record_stride = 0;
};

struct VehicleInfo {
    std::uintptr_t entity = 0;
    std::uint32_t handle = 0;
    std::uintptr_t record = 0;
    std::uint64_t record_stride = 0;
    float velocity[3]{};
    float speed = 0.0f;
};

VehicleInfo g_cached_vehicle;
std::uint64_t g_cached_vehicle_ms = 0;
bool g_cached_vehicle_valid = false;

bool descriptor(std::uint32_t handle, std::uintptr_t& out, std::uint32_t& width, std::string& err) {
    const std::uintptr_t address = g_descriptors + ((handle >> 17) & 31u) * 0x238u;
    std::uint32_t capacity = 0;
    if (!read_u32(address + 0x10, capacity, err) || !read_u32(address + 0x14, width, err)) return false;
    if (!(capacity > 0 && capacity <= 0x20000u) || !(width > 0 && width <= 256u)) {
        err = "unrecognized component-table bounds";
        return false;
    }
    if ((handle & 0x1FFFFu) >= capacity) {
        err = "entity index outside archetype";
        return false;
    }
    out = address;
    return true;
}

bool slot(std::uint32_t handle, std::uint32_t slot_index, SlotInfo& out, bool& present, std::string& err) {
    present = false;
    std::uintptr_t desc = 0;
    std::uint32_t width = 0;
    if (!descriptor(handle, desc, width, err)) return false;
    if (slot_index >= width) {
        err = "invalid component slot";
        return false;
    }
    std::uint64_t mapping = 0;
    if (!read_u64(desc + 0x20, mapping, err)) return false;
    const std::uintptr_t map_addr = static_cast<std::uintptr_t>(mapping) +
        ((static_cast<std::uint64_t>(handle & 0x1FFFFu) * width + slot_index) * 2u);
    std::uint16_t index = 0;
    if (!read_u16(map_addr, index, err)) return false;
    if (index == 65535u) return true;
    std::uint64_t arrays = 0;
    if (!read_u64(desc + 0x30, arrays, err)) return false;
    std::array<std::uint8_t, 16> raw{};
    if (!read_array(static_cast<std::uintptr_t>(arrays) + static_cast<std::uintptr_t>(slot_index) * 16u, raw, err)) return false;
    std::uint64_t array = 0, stride = 0;
    std::memcpy(&array, raw.data(), 8);
    std::memcpy(&stride, raw.data() + 8, 8);
    if (!array || !(stride > 0 && stride <= 0x100000u)) {
        err = "unrecognized component array";
        return false;
    }
    out.address = static_cast<std::uintptr_t>(array) + static_cast<std::uintptr_t>(index) * stride;
    out.stride = stride;
    present = true;
    return true;
}

bool component(std::uint32_t handle, std::uint32_t field, SlotInfo& out, bool& present, std::string& err) {
    present = false;
    std::uintptr_t desc = 0;
    std::uint32_t width = 0;
    if (!descriptor(handle, desc, width, err)) return false;
    std::uint8_t slot_index = 0;
    if (!read_u8(desc + field, slot_index, err)) return false;
    if (slot_index == 255u) return true;
    return slot(handle, slot_index, out, present, err);
}

bool entity(std::uint32_t handle, EntityInfo& out, bool& found, std::string& err) {
    found = false;
    SlotInfo record;
    bool present = false;
    if (!component(handle, 0x66, record, present, err)) return false;
    if (!present) return true;
    std::uint64_t raw_entity = 0;
    if (!read_u64(record.address + 8, raw_entity, err)) return false;
    const std::uintptr_t ent = static_cast<std::uintptr_t>(raw_entity & ~15ull);
    if (!ent) return true;
    std::array<std::uint8_t, 0xA0> header{};
    if (!read_array(ent, header, err)) return false;
    std::uint32_t actual_handle = 0;
    std::memcpy(&actual_handle, header.data() + 0x9C, 4);
    const std::uint32_t expected_type = (handle >> 17) & 31u;
    if (header[0x30] != expected_type ||
        (actual_handle & 0x1FFFFu) != (handle & 0x1FFFFu)) {
        return true;
    }
    out.entity = ent;
    out.actual_handle = actual_handle;
    out.record = record.address;
    out.record_stride = record.stride;
    found = true;
    return true;
}

bool player(EntityInfo& out, bool& found, std::string& err) {
    found = false;
    const std::uintptr_t desc = g_descriptors + 3u * 0x238u;
    std::uint32_t capacity = 0;
    if (!read_u32(desc + 0x10, capacity, err)) return false;
    if (!(capacity > 0 && capacity <= 4096u)) {
        err = "unexpected pedestrian capacity";
        return false;
    }
    std::uint64_t flags_ptr = 0;
    if (!read_u64(g_flags_global, flags_ptr, err)) return false;
    std::vector<std::uint8_t> flags(capacity);
    if (!read_block(static_cast<std::uintptr_t>(flags_ptr), flags.data(), flags.size(), err)) return false;
    int matches = 0;
    EntityInfo match;
    for (std::uint32_t index = 0; index < capacity; ++index) {
        if (!(flags[index] & 2u)) continue;
        EntityInfo candidate;
        bool candidate_found = false;
        if (!entity(0x60000u | index, candidate, candidate_found, err)) return false;
        if (candidate_found) {
            ++matches;
            match = candidate;
        }
    }
    if (matches != 1) return true;
    out = match;
    found = true;
    return true;
}

bool vehicle_component(std::uint32_t handle, std::uint32_t slot_index, SlotInfo& out, bool& present, std::string& err) {
    present = false;
    if ((handle & 0x3E0000u) != 0x40000u) return true;
    std::uint32_t width = 0;
    if (!read_u32(g_vehicle_width, width, err)) return false;
    if (!(width > 0 && width <= 128u) || slot_index >= width) {
        err = "unexpected vehicle component bounds";
        return false;
    }
    std::uint64_t mapping = 0, arrays = 0;
    if (!read_u64(g_vehicle_mapping, mapping, err) || !read_u64(g_vehicle_arrays, arrays, err)) return false;
    const std::uintptr_t map_addr = static_cast<std::uintptr_t>(mapping) +
        ((static_cast<std::uint64_t>(handle & 0x1FFFFu) * width + slot_index) * 2u);
    std::uint16_t index = 0;
    if (!read_u16(map_addr, index, err)) return false;
    if (index == 65535u) return true;
    std::array<std::uint8_t, 16> raw{};
    if (!read_array(static_cast<std::uintptr_t>(arrays) + static_cast<std::uintptr_t>(slot_index) * 16u, raw, err)) return false;
    std::uint64_t array = 0, stride = 0;
    std::memcpy(&array, raw.data(), 8);
    std::memcpy(&stride, raw.data() + 8, 8);
    if (!array || !(stride >= 8u && stride <= 65536u)) {
        err = "unexpected vehicle component allocation";
        return false;
    }
    out.address = static_cast<std::uintptr_t>(array) + static_cast<std::uintptr_t>(index) * stride;
    out.stride = stride;
    present = true;
    return true;
}

bool current_vehicle(VehicleInfo& out, bool& found, std::string& err) {
    found = false;
    EntityInfo ped;
    bool ped_found = false;
    if (!player(ped, ped_found, err)) return false;
    if (!ped_found || !ped.actual_handle) return true;

    SlotInfo attachment, interaction;
    bool has_attachment = false, has_interaction = false;
    if (!slot(ped.actual_handle, 7, attachment, has_attachment, err)) return false;
    if (!slot(ped.actual_handle, 20, interaction, has_interaction, err)) return false;
    if (!has_attachment || attachment.stride != 0x160 || !has_interaction || interaction.stride < 0x84) {
        return true;
    }

    std::array<std::uint8_t, 24> att_raw{};
    if (!read_array(attachment.address, att_raw, err)) return false;
    std::uint64_t vtable = 0, owner = 0, attached_vehicle = 0;
    std::memcpy(&vtable, att_raw.data(), 8);
    std::memcpy(&owner, att_raw.data() + 8, 8);
    std::memcpy(&attached_vehicle, att_raw.data() + 0x10, 8);
    if (vtable != g_base + 0x65A7060u || (owner & ~15ull) != ped.entity) return true;

    std::uint32_t candidate = 0;
    if (!read_u32(interaction.address + 0x80, candidate, err)) return false;
    if ((candidate & 0x3E0000u) != 0x40000u) return true;

    EntityInfo vehicle;
    bool vehicle_found = false;
    if (!entity(candidate, vehicle, vehicle_found, err)) return false;
    if (!vehicle_found || vehicle.actual_handle != candidate) return true;
    if (attached_vehicle != vehicle.entity) return true;
    if (vehicle.record_stride != 0x5E0u) {
        err = "unrecognized vehicle physical-component layout";
        return false;
    }
    std::uint64_t record_vtable = 0;
    if (!read_u64(vehicle.record, record_vtable, err)) return false;
    const std::uint64_t vt_off = record_vtable >= g_base ? record_vtable - g_base : 0;
    if (vt_off != 0x65431D0u && vt_off != 0x6545240u) {
        err = "unrecognized vehicle physical-component vtable";
        return false;
    }
    std::array<std::uint8_t, 12> vel_raw{};
    if (!read_array(vehicle.record + 0x80, vel_raw, err)) return false;
    float vel[3]{};
    std::memcpy(vel, vel_raw.data(), 12);
    if (!std::isfinite(vel[0]) || !std::isfinite(vel[1]) || !std::isfinite(vel[2]) ||
        std::fabs(vel[0]) >= 180.0f || std::fabs(vel[1]) >= 180.0f || std::fabs(vel[2]) >= 180.0f) {
        return true;
    }
    const float speed = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    if (!std::isfinite(speed) || speed >= 180.0f) return true;

    out.entity = vehicle.entity;
    out.handle = candidate;
    out.record = vehicle.record;
    out.record_stride = vehicle.record_stride;
    std::memcpy(out.velocity, vel, sizeof(vel));
    out.speed = speed;
    found = true;
    return true;
}

bool wheels(const VehicleInfo& vehicle, WheelSample* out, int& count, std::string& err) {
    count = 0;
    SlotInfo component_info;
    bool present = false;
    if (!vehicle_component(vehicle.handle, 50, component_info, present, err)) return false;
    if (!present || component_info.stride != 0x400u) {
        err = "unsupported wheel component layout";
        return false;
    }

    std::array<std::uint8_t, 0xA0> raw{};
    if (!read_array(component_info.address, raw, err)) return false;
    std::uint64_t vtable = 0, owner = 0, array = 0;
    std::uint32_t wheel_count = 0;
    std::memcpy(&vtable, raw.data(), 8);
    std::memcpy(&owner, raw.data() + 8, 8);
    std::memcpy(&wheel_count, raw.data() + 0x94, 4);
    std::memcpy(&array, raw.data() + 0x98, 8);
    if (vtable != g_base + 0x6545ED0u || (owner & ~15ull) != vehicle.entity) {
        err = "wheel component owner/type mismatch";
        return false;
    }
    if (!array || !(wheel_count >= 1u && wheel_count <= 16u)) {
        err = "unexpected native wheel count";
        return false;
    }

    std::array<std::uint8_t, 16 * 8> ptr_raw{};
    if (!read_block(static_cast<std::uintptr_t>(array), ptr_raw.data(), wheel_count * 8u, err)) return false;
    std::uint64_t pointers[kMaxWheels]{};
    for (std::uint32_t i = 0; i < wheel_count; ++i) {
        std::memcpy(&pointers[i], ptr_raw.data() + i * 8u, 8);
        if (!pointers[i]) {
            err = "invalid wheel pointer";
            return false;
        }
        for (std::uint32_t j = 0; j < i; ++j) {
            if (pointers[j] == pointers[i]) {
                err = "duplicate wheel pointer";
                return false;
            }
        }
    }

    for (std::uint32_t i = 0; i < wheel_count; ++i) {
        const std::uintptr_t address = static_cast<std::uintptr_t>(pointers[i]);
        std::array<std::uint8_t, 0x20> header{};
        std::array<std::uint8_t, 0x40> slip{};
        std::array<std::uint8_t, 0x40> metadata{};
        std::uint32_t contact = 0;
        float radius = 0.0f;
        if (!read_array(address, header, err) ||
            !read_u32(address + 0xA0, contact, err) ||
            !read_array(address + 0xB60, slip, err) ||
            !read_array(address + 0x1160, metadata, err) ||
            !read_f32(address + 0x1290, radius, err)) {
            return false;
        }
        std::uint64_t owner_meta = 0, angular_state = 0;
        std::memcpy(&owner_meta, metadata.data(), 8);
        std::memcpy(&angular_state, metadata.data() + 0x28, 8);
        if (owner_meta != vehicle.entity || angular_state != address) {
            err = "unsupported wheel owner/angular-state linkage";
            return false;
        }
        WheelSample sample;
        if (!decode_wheel_raw(header.data(), slip.data(), metadata.data(), radius, contact, address, sample)) {
            err = "wheel telemetry out of bounds";
            return false;
        }
        out[i] = sample;
    }

    EntityInfo resolved;
    bool resolved_found = false;
    if (!entity(vehicle.handle, resolved, resolved_found, err)) return false;
    if (!resolved_found || resolved.actual_handle != vehicle.handle || resolved.entity != vehicle.entity) {
        err = "vehicle changed during wheel read";
        return false;
    }
    count = static_cast<int>(wheel_count);
    return true;
}

bool paused_read(bool& paused, std::string& err) {
    paused = false;
    std::uint8_t value = 0;
    if (!read_u8(g_pause_flag, value, err)) return false;
    paused = value != 0;
    return true;
}

} // namespace

bool initialize(std::uintptr_t image_base, std::string& detail) {
    g_base = image_base;
    g_ready = false;
    g_wheel_support = false;
    g_descriptors = g_flags_global = g_pause_flag = 0;
    g_vehicle_width = g_vehicle_mapping = g_vehicle_arrays = 0;
    g_cached_vehicle_valid = false;
    g_cached_vehicle_ms = 0;
    g_error.clear();
    if (!g_base) {
        detail = "game image base is unavailable";
        return false;
    }

    struct Sig { std::uintptr_t rva; const char* hex; const char* name; };
    constexpr Sig vehicle_sigs[] = {
        {0x50BB780u, "b811050000488d15243cb005", "vehicle descriptor"},
        {0x4E238F0u, "81e1ffff010081f9ffff01007410", "entity flags"},
        {0x4DC3790u, "c5f96f01c5f969c8c5f172e110c5f85bc9c5f1c6c903c4e279980de1643901c5f8290ac3", "world position"},
        {0x6159C90u, "00000042000000420000000000000000", "world constants"},
        {0x4F7B6A0u, "803dd1ab4c02000f95c0c3", "pause flag"},
        {0x50572A0u, "89c82500003e003d00000400753a81", "vehicle width"},
        {0x5056860u, "89c82500003e003d00000400753a81", "vehicle mapping"},
        {0x51912B8u, "488b41184885c00f841f060000488b80f0000000488986", "engine wrapper"},
        {0x5198A98u, "498b9ea0020000", "engine access"},
        {0x5198AEBu, "c5fa106b34", "vehicle dynamics"},
    };
    for (const auto& sig : vehicle_sigs) {
        if (!verify_signature(sig.rva, sig.hex, sig.name, detail)) {
            return false;
        }
    }

    std::string err;
    if (!rip(0x50BB785u, 7, 3, g_descriptors, err) ||
        !rip(0x4E238FEu, 7, 3, g_flags_global, err) ||
        !rip(0x4F7B6A0u, 7, 2, g_pause_flag, err) ||
        !rip(0x50572B4u, 7, 3, g_vehicle_width, err) ||
        !rip(0x50572BBu, 7, 3, g_vehicle_mapping, err) ||
        !rip(0x50572D1u, 7, 3, g_vehicle_arrays, err)) {
        detail = "vehicle globals: " + err;
        return false;
    }
    if (!g_descriptors || !g_flags_global || !g_pause_flag ||
        !g_vehicle_width || !g_vehicle_mapping || !g_vehicle_arrays) {
        detail = "vehicle globals: null pointer";
        return false;
    }
    g_ready = true;

    constexpr Sig wheel_sigs[] = {
        {0x518EC87u, "c5fa104114c5fa114118c5fa114914c3", "wheel angular setter"},
        {0x518EEAFu, "c5fa16f2c5d25ceec5d25ef7", "wheel slip division"},
        {0x518EBA0u, "c5f82802c5f8298180000000", "wheel output storage"},
        {0x4FBCFC4u, "85c90f95c04120c04180f801", "wheel contact predicate"},
    };
    for (const auto& sig : wheel_sigs) {
        if (!verify_signature(sig.rva, sig.hex, sig.name, detail)) {
            g_wheel_support = false;
            detail = "vehicle signatures ok; wheel signatures failed: " + detail;
            return true;
        }
    }
    g_wheel_support = true;
    detail = "vehicle and wheel signatures matched";
    return true;
}

bool ready() noexcept {
    return g_ready;
}

bool has_wheel_support() noexcept {
    return g_wheel_support;
}

bool has_drivetrain_support() noexcept {
    return false;
}

bool is_paused() noexcept {
    if (!g_ready) return false;
    bool paused = false;
    std::string err;
    return paused_read(paused, err) && paused;
}

VehicleMemSnapshot sample() noexcept {
    VehicleMemSnapshot snapshot{};
    if (!g_ready || !g_wheel_support) {
        g_error = "wheel telemetry is not initialized";
        return snapshot;
    }
    std::string err;
    bool paused = false;
    if (!paused_read(paused, err)) {
        g_error = "pause check: " + err;
        return snapshot;
    }
    if (paused) {
        snapshot.paused = true;
        return snapshot;
    }

    WheelSample wheels_out[kMaxWheels]{};
    int wheel_count = 0;
    const auto now = GetTickCount64();
    bool resolved = false;
    if (g_cached_vehicle_valid && now - g_cached_vehicle_ms < 1000) {
        if (wheels(g_cached_vehicle, wheels_out, wheel_count, err)) {
            resolved = true;
        } else {
            g_cached_vehicle_valid = false;
        }
    }
    if (!resolved) {
        VehicleInfo vehicle;
        bool vehicle_found = false;
        if (!current_vehicle(vehicle, vehicle_found, err)) {
            g_error = "vehicle resolve: " + err;
            return snapshot;
        }
        if (!vehicle_found) {
            g_error = "no player vehicle";
            g_cached_vehicle_valid = false;
            return snapshot;
        }
        g_cached_vehicle = vehicle;
        g_cached_vehicle_ms = GetTickCount64();
        g_cached_vehicle_valid = true;
        if (!wheels(g_cached_vehicle, wheels_out, wheel_count, err)) {
            g_cached_vehicle_valid = false;
            g_error = "wheel read: " + err;
            return snapshot;
        }
    }

    snapshot.vehicle_valid = true;
    snapshot.vehicle_handle = g_cached_vehicle.handle;
    snapshot.has_wheels = true;
    snapshot.wheel_count = wheel_count;
    for (int i = 0; i < wheel_count; ++i) snapshot.wheels[i] = wheels_out[i];
    g_error.clear();
    return snapshot;
}

const std::string& last_error() {
    return g_error;
}

} // namespace it_wheel
