#include "settings.hpp"

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <string>

#include "net/protocol.hpp"

namespace client {
namespace {

std::filesystem::path file() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return std::filesystem::path(path).parent_path() / "behind-you.cfg";
}

template <typename Number>
void read(const std::string& text, Number& out, Number low, Number high) {
    Number value{};
    const auto [stopped, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error == std::errc{} && value >= low && value <= high) {
        out = value;
    }
}

}  // namespace

Settings Settings::load() {
    Settings s;
    char user[64] = {};
    DWORD length = sizeof(user);
    if (GetUserNameA(user, &length) && user[0] != 0) {
        s.name = user;
        s.name[0] = static_cast<char>(s.name[0] >= 'a' && s.name[0] <= 'z' ? s.name[0] - 'a' + 'A' : s.name[0]);
        s.name.resize(std::min(s.name.size(), net::max_name_length));
    }
    std::ifstream in(file());
    for (std::string line; std::getline(in, line);) {
        const auto split = line.find(' ');
        const std::string key = line.substr(0, split);
        const std::string value = split == std::string::npos ? "" : line.substr(split + 1);
        int number = 0;
        if (key == "name" && !value.empty()) s.name = value.substr(0, net::max_name_length);
        if (key == "address") s.address = value.substr(0, 100);
        if (key == "quality") {
            number = static_cast<int>(s.quality);
            read(value, number, 0, 3);
            s.quality = static_cast<render::Quality>(number);
        }
        if (key == "fullscreen") s.fullscreen = value != "0";
        if (key == "sensitivity") read(value, s.sensitivity, 0.0f, 1.0f);
        if (key == "volume") read(value, s.volume, 0.0f, 1.0f);
        if (key == "music") read(value, s.music, 0.0f, 1.0f);
        if (key == "bots") read(value, s.bots, 0, 3);
    }
    return s;
}

void Settings::save() const {
    std::ofstream out(file());
    out << "name " << name << "\naddress " << address << "\nquality " << static_cast<int>(quality) << "\nfullscreen "
        << fullscreen << "\nsensitivity " << sensitivity << "\nvolume " << volume << "\nmusic " << music << "\nbots " << bots << '\n';
}

}  // namespace client
