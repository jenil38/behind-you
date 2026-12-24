#pragma once

#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "net/framing.hpp"
#include "net/socket.hpp"

namespace net {

// A socket that speaks in whole frames.
class Connection {
public:
    explicit Connection(Socket socket) : socket_(std::move(socket)) {}

    void queue(std::span<const std::uint8_t> encoded_frame);
    // Sends what it can without waiting and keeps the rest. False once the
    // connection is lost, or the other side has fallen too far behind.
    bool flush();
    // Reads at most max_bytes. False once the other side has closed; frames that
    // arrived before that can still be taken.
    bool receive(std::size_t max_bytes);
    FrameDecoder::Result next_frame(Frame& out) { return decoder_.next(out); }
    void finish_sending() { socket_.finish_sending(); }

private:
    Socket socket_;
    FrameDecoder decoder_;
    std::vector<std::uint8_t> outgoing_;
};

}  // namespace net
