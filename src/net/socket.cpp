#include "net/socket.hpp"

#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <utility>

namespace net {
namespace {

void ensure_winsock() {
    struct Session {
        Session() {
            WSADATA data;
            if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
                throw NetError("Could not start Winsock");
            }
        }
        ~Session() { WSACleanup(); }
    };
    static const Session session;
}

NetError last_error(const std::string& what) {
    return NetError(what + " (Winsock error " + std::to_string(WSAGetLastError()) + ")");
}

void configure(SOCKET handle) {
    u_long non_blocking = 1;
    ioctlsocket(handle, FIONBIO, &non_blocking);
    // By default TCP holds small messages back to batch them. That would add
    // tens of milliseconds to every input.
    const BOOL no_delay = TRUE;
    setsockopt(handle, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&no_delay),
               sizeof(no_delay));
}

int clamp_length(std::size_t size) {
    return static_cast<int>(std::min<std::size_t>(size, 1 << 20));
}

IoResult to_result(int count) {
    if (count >= 0) {
        return {IoStatus::ok, static_cast<std::size_t>(count)};
    }
    return {WSAGetLastError() == WSAEWOULDBLOCK ? IoStatus::would_block : IoStatus::closed, 0};
}

}  // namespace

Socket Socket::connect(const std::string& host, std::uint16_t port, int timeout_ms) {
    ensure_winsock();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0) {
        throw NetError("Could not find the address " + host);
    }
    const SOCKET handle = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (handle == INVALID_SOCKET) {
        freeaddrinfo(found);
        throw last_error("Could not create a socket");
    }
    Socket socket(handle);  // closes the handle if anything below throws
    configure(handle);
    const int started = ::connect(handle, found->ai_addr, static_cast<int>(found->ai_addrlen));
    const int error = WSAGetLastError();
    freeaddrinfo(found);

    const std::string target = host + ":" + std::to_string(port);
    if (started != 0) {
        if (error != WSAEWOULDBLOCK) {
            throw NetError("Could not connect to " + target);
        }
        fd_set writable;
        fd_set failed;
        FD_ZERO(&writable);
        FD_ZERO(&failed);
        FD_SET(handle, &writable);
        FD_SET(handle, &failed);
        const timeval timeout{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
        const int ready = select(0, nullptr, &writable, &failed, &timeout);
        if (ready == 0) {
            throw NetError("No answer from " + target);
        }
        if (ready < 0 || FD_ISSET(handle, &failed)) {
            throw NetError("No server is running at " + target);
        }
    }
    return socket;
}

Socket::~Socket() {
    if (handle_ != INVALID_SOCKET) {
        closesocket(handle_);
    }
}

Socket::Socket(Socket&& other) noexcept : handle_(std::exchange(other.handle_, INVALID_SOCKET)) {}

Socket& Socket::operator=(Socket&& other) noexcept {
    std::swap(handle_, other.handle_);
    return *this;
}

IoResult Socket::send(std::span<const std::uint8_t> data) {
    return to_result(
        ::send(handle_, reinterpret_cast<const char*>(data.data()), clamp_length(data.size()), 0));
}

IoResult Socket::receive(std::span<std::uint8_t> buffer) {
    const int count =
        ::recv(handle_, reinterpret_cast<char*>(buffer.data()), clamp_length(buffer.size()), 0);
    // Reading zero bytes is how TCP reports that the other side has finished.
    return count == 0 ? IoResult{} : to_result(count);
}

void Socket::finish_sending() { shutdown(handle_, SD_SEND); }

std::string local_address() {
    ensure_winsock();
    // "Connecting" with UDP sends nothing. It only makes Windows choose the network
    // it would use, and with it the address others can answer to.
    const SOCKET handle = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (handle == INVALID_SOCKET) {
        return {};
    }
    sockaddr_in outside{};
    outside.sin_family = AF_INET;
    outside.sin_port = htons(9);
    inet_pton(AF_INET, "192.0.2.1", &outside.sin_addr);  // reserved for examples, never a real computer
    sockaddr_in own{};
    int length = sizeof(own);
    char text[INET_ADDRSTRLEN] = {};
    if (::connect(handle, reinterpret_cast<const sockaddr*>(&outside), sizeof(outside)) == 0 &&
        getsockname(handle, reinterpret_cast<sockaddr*>(&own), &length) == 0) {
        inet_ntop(AF_INET, &own.sin_addr, text, sizeof(text));
    }
    closesocket(handle);
    return text;
}

Listener::Listener(std::uint16_t port, bool loopback_only) {
    ensure_winsock();
    const SOCKET handle = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (handle == INVALID_SOCKET) {
        throw last_error("Could not create a socket");
    }
    handle_ = handle;
    const auto fail = [&](const std::string& what) {
        const NetError error = last_error(what);
        closesocket(handle);
        return error;
    };
    // Without this, Windows lets a second program share, and steal, the port.
    const BOOL exclusive = TRUE;
    setsockopt(handle, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive),
               sizeof(exclusive));
    u_long non_blocking = 1;
    ioctlsocket(handle, FIONBIO, &non_blocking);

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(loopback_only ? INADDR_LOOPBACK : INADDR_ANY);
    if (bind(handle, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        throw fail("Could not use port " + std::to_string(port) + "; is a server already running?");
    }
    if (listen(handle, SOMAXCONN) != 0) {
        throw fail("Could not listen for players");
    }
    int length = sizeof(address);
    getsockname(handle, reinterpret_cast<sockaddr*>(&address), &length);
    port_ = ntohs(address.sin_port);
}

Listener::~Listener() { closesocket(handle_); }

std::optional<Socket> Listener::accept() {
    const SOCKET handle = ::accept(handle_, nullptr, nullptr);
    if (handle == INVALID_SOCKET) {
        return std::nullopt;
    }
    configure(handle);
    return Socket(handle);
}

}  // namespace net
