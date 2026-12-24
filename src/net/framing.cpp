#include "net/framing.hpp"

#include <stdexcept>

namespace net {

std::vector<std::uint8_t> encode_frame(std::uint8_t type, std::span<const std::uint8_t> payload) {
    const std::size_t length = payload.size() + 1;
    if (length > max_frame_length) {
        throw std::length_error("message is too long for one frame");
    }
    std::vector<std::uint8_t> out;
    out.reserve(length + 2);
    out.push_back(static_cast<std::uint8_t>(length));
    out.push_back(static_cast<std::uint8_t>(length >> 8));
    out.push_back(type);
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

void FrameDecoder::feed(std::span<const std::uint8_t> bytes) {
    // Drop what has already been read, so the buffer cannot grow for ever.
    buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(read_));
    read_ = 0;
    buffer_.insert(buffer_.end(), bytes.begin(), bytes.end());
}

FrameDecoder::Result FrameDecoder::next(Frame& out) {
    if (malformed_) {
        return Result::malformed;
    }
    const std::span<const std::uint8_t> unread = std::span(buffer_).subspan(read_);
    if (unread.size() < 2) {
        return Result::need_more;
    }
    const std::size_t length = unread[0] | (static_cast<std::size_t>(unread[1]) << 8);
    // Check before waiting for the rest: a huge length must not make us buffer it.
    if (length == 0 || length > max_frame_length) {
        malformed_ = true;
        return Result::malformed;
    }
    if (unread.size() < 2 + length) {
        return Result::need_more;
    }
    const auto payload = unread.subspan(3, length - 1);
    out.type = unread[2];
    out.payload.assign(payload.begin(), payload.end());
    read_ += 2 + length;
    return Result::frame;
}

}  // namespace net
