#include "bot/player.hpp"

#include <array>

namespace bot {
namespace {

constexpr std::array names{"Ash", "Kit", "Robin", "Sky"};

}  // namespace

Player::Player(const std::string& host, std::uint16_t port, int number, std::uint32_t seed)
    : name_(names[static_cast<std::size_t>(number) % names.size()]),
      client_(host, port, name_),
      brain_(seed) {}

bool Player::update() {
    client_.poll();
    for (const sim::Snapshot& snapshot : client_.take_snapshots()) {
        ++snapshots_;
        levels_cleared_ += snapshot.phase != phase_ &&
                           (snapshot.phase == sim::Phase::cleared || snapshot.phase == sim::Phase::won);
        phase_ = snapshot.phase;
        brain_.observe(snapshot);
    }
    if (client_.status() == client::NetClient::Status::playing) {
        client_.send_input(brain_.think());
    }
    return client_.status() != client::NetClient::Status::closed;
}

}  // namespace bot
