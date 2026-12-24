#pragma once

#include <bit>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "math/vec3.hpp"

namespace net {

// Builds a message. Numbers are always little-endian, whatever the machine.
class ByteWriter {
public:
    void u8(std::uint8_t v) { bytes_.push_back(v); }
    void u16(std::uint16_t v) {
        u8(static_cast<std::uint8_t>(v));
        u8(static_cast<std::uint8_t>(v >> 8));
    }
    void u32(std::uint32_t v) {
        u16(static_cast<std::uint16_t>(v));
        u16(static_cast<std::uint16_t>(v >> 16));
    }
    void f32(float v) { u32(std::bit_cast<std::uint32_t>(v)); }
    void vec3(math::Vec3 v) {
        f32(v.x);
        f32(v.y);
        f32(v.z);
    }
    // Length-prefixed; anything past 255 bytes is dropped.
    void text(std::string_view v) {
        v = v.substr(0, 255);
        u8(static_cast<std::uint8_t>(v.size()));
        bytes_.insert(bytes_.end(), v.begin(), v.end());
    }
    const std::vector<std::uint8_t>& bytes() const { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

// Reads untrusted bytes. Running past the end never touches memory outside the
// message: it returns zeros and marks the reader as failed. Read everything,
// then check complete() once.
class ByteReader {
public:
    explicit ByteReader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    std::uint8_t u8() {
        if (position_ >= bytes_.size()) {
            failed_ = true;
            return 0;
        }
        return bytes_[position_++];
    }
    std::uint16_t u16() {
        const std::uint16_t low = u8();
        const std::uint16_t high = u8();
        return static_cast<std::uint16_t>(low | (high << 8));
    }
    std::uint32_t u32() {
        const std::uint32_t low = u16();
        const std::uint32_t high = u16();
        return low | (high << 16);
    }
    float f32() { return std::bit_cast<float>(u32()); }
    math::Vec3 vec3() {
        const float x = f32();
        const float y = f32();
        const float z = f32();
        return {x, y, z};
    }
    std::string text() {
        std::string out(u8(), '\0');
        for (char& c : out) {
            c = static_cast<char>(u8());
        }
        return out;
    }
    // True if nothing was missing and nothing is left over.
    bool complete() const { return !failed_ && position_ == bytes_.size(); }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t position_ = 0;
    bool failed_ = false;
};

}  // namespace net
