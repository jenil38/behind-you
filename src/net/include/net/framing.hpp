#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace net {

// TCP delivers a stream of bytes, not messages: one send may arrive in pieces,
// or several may arrive together. Each message is therefore sent as a frame:
//
//   [length: u16] [type: u8] [payload: length - 1 bytes]
inline constexpr std::size_t max_frame_length = 2048;

struct Frame {
    std::uint8_t type = 0;
    std::vector<std::uint8_t> payload;
};

std::vector<std::uint8_t> encode_frame(std::uint8_t type, std::span<const std::uint8_t> payload);

// Turns received bytes back into frames.
class FrameDecoder {
public:
    enum class Result { frame, need_more, malformed };

    void feed(std::span<const std::uint8_t> bytes);
    // Call until it stops returning `frame`. After `malformed` the stream can't
    // be trusted again, so every later call also returns `malformed`.
    Result next(Frame& out);

private:
    std::vector<std::uint8_t> buffer_;
    std::size_t read_ = 0;
    bool malformed_ = false;
};

}  // namespace net
