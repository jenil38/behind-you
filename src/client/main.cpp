#define NOMINMAX
#include <windows.h>

#include <io.h>

#include <charconv>
#include <exception>
#include <iostream>
#include <string>
#include <string_view>

#include "game.hpp"

namespace {

constexpr const char* usage = "Usage: client [address[:port]] [name] [--window] [--behind] [--solo] [--demo] [--level 1-4]\n"
                              "  address   join this game at once instead of showing the menu\n"
                              "  --window  do not fill the screen\n"
                              "  --behind  open behind the other windows\n"
                              "  --solo    start at once, with computer players\n"
                              "  --demo    the same, and the computer plays for you too\n"
                              "  --level   the first level of a game started here\n";

// Started with a double click, the console closes at once, and nobody could read why.
void explain(const std::string& problem) {
    std::cerr << "Fatal: " << problem << '\n';
    DWORD processes[2]{};
    if (_isatty(_fileno(stderr)) && GetConsoleProcessList(processes, 2) == 1) {
        const std::string text = problem + "\n\nThe game needs a graphics card with OpenGL 4.3. If this one is not older than about "
                                           "ten years, a new graphics driver may help.";
        MessageBoxA(nullptr, text.c_str(), "Behind You cannot start", MB_OK | MB_ICONERROR);
    }
}

}  // namespace

int main(int argc, char** argv) try {
    client::Launch launch;
    int plain = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (argument == "--window") {
            launch.windowed = true;
        } else if (argument == "--behind") {
            launch.behind = true;
        } else if (argument == "--solo") {
            launch.solo = true;
        } else if (argument == "--demo") {
            launch.demo = true;
        } else if (argument == "--level" && i + 1 < argc) {
            const std::string_view text = argv[++i];
            const auto [stopped, error] = std::from_chars(text.data(), text.data() + text.size(), launch.level);
            if (error != std::errc{} || launch.level < 1 || launch.level > static_cast<int>(sim::levels().size())) {
                std::cerr << usage;
                return 2;
            }
            --launch.level;
        } else if (!argument.starts_with("--") && plain < 2) {
            (plain++ == 0 ? launch.address : launch.name) = argument;
        } else {
            std::cerr << usage;
            return 2;
        }
    }
    launch.solo = launch.address.empty() && (launch.solo || launch.demo);
    client::Game(launch).run();
} catch (const std::exception& error) {
    explain(error.what());
    return 1;
}
