#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>

namespace net {

struct NetError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

enum class IoStatus {
    ok,
    would_block,  // nothing to read, or no room to send, right now
    closed,       // the other side finished, or the connection failed
};

struct IoResult {
    IoStatus status = IoStatus::closed;
    std::size_t bytes = 0;
};

// A connected, non-blocking TCP socket. Closes itself. Winsock types stay out of
// this header so that <winsock2.h> never leaks into the rest of the project.
class Socket {
public:
    // Blocks for at most timeout_ms. Throws NetError if it cannot connect.
    static Socket connect(const std::string& host, std::uint16_t port, int timeout_ms = 3000);

    explicit Socket(std::uintptr_t handle) : handle_(handle) {}
    ~Socket();
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;

    // May send only part of the data; `bytes` says how much.
    IoResult send(std::span<const std::uint8_t> data);
    IoResult receive(std::span<std::uint8_t> buffer);
    // Tells the other side nothing more is coming, without losing data in flight.
    void finish_sending();

private:
    std::uintptr_t handle_;
};

// This computer's address on the local network. Empty without one.
std::string local_address();

class Listener {
public:
    // Port 0 picks a free one. Throws NetError if the port is taken.
    Listener(std::uint16_t port, bool loopback_only);
    ~Listener();
    Listener(const Listener&) = delete;
    Listener& operator=(const Listener&) = delete;

    std::optional<Socket> accept();
    std::uint16_t port() const { return port_; }

private:
    std::uintptr_t handle_;
    std::uint16_t port_ = 0;
};

}  // namespace net
