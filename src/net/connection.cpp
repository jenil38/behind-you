#include "net/connection.hpp"

#include <algorithm>
#include <array>

namespace net {
namespace {
// Several seconds of snapshots. A client this far behind will not catch up.
constexpr std::size_t max_outgoing = 256 * 1024;
}  // namespace

void Connection::queue(std::span<const std::uint8_t> encoded_frame) {
    outgoing_.insert(outgoing_.end(), encoded_frame.begin(), encoded_frame.end());
}

bool Connection::flush() {
    std::size_t sent = 0;
    while (sent < outgoing_.size()) {
        const IoResult result = socket_.send(std::span(outgoing_).subspan(sent));
        if (result.status == IoStatus::closed) {
            return false;
        }
        if (result.status == IoStatus::would_block) {
            break;
        }
        sent += result.bytes;
    }
    outgoing_.erase(outgoing_.begin(), outgoing_.begin() + static_cast<std::ptrdiff_t>(sent));
    return outgoing_.size() <= max_outgoing;
}

bool Connection::receive(std::size_t max_bytes) {
    std::array<std::uint8_t, 4096> buffer;
    while (max_bytes > 0) {
        const IoResult result =
            socket_.receive(std::span(buffer).first(std::min(max_bytes, buffer.size())));
        if (result.status != IoStatus::ok) {
            return result.status == IoStatus::would_block;
        }
        decoder_.feed(std::span(buffer).first(result.bytes));
        max_bytes -= result.bytes;
    }
    return true;
}

}  // namespace net
