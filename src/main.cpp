/**
 * @file main.cpp
 * @brief Minimal deterministic verifier CLI for 50-Floor Magic Tower (Pure Edition Ver 3.0 / 1725).
 *
 * Supports:
 *   - `mota51 verify <route.tokens|replay.h5route|-> [repetitions]`
 *   - `mota51 replay-prefix <route> [repetitions]`
 *   - `mota51 trace-prefix <route>`
 */
#include "mota51/game.hpp"
#include "mota51/replay.hpp"

#include <charconv>
#include <chrono>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

void print_state(const mota51::Snapshot& s) {
    std::cout << "floor=" << s.floor << " x=" << s.x << " y=" << s.y
              << " hp=" << s.stats.hp << " atk=" << s.stats.attack << " def=" << s.stats.defense
              << " shield=" << s.stats.shield << " gold=" << s.stats.gold
              << " yellow=" << s.yellow_keys << " blue=" << s.blue_keys << " red=" << s.red_keys << '\n';
}

int usage() {
    std::cerr << "Usage: mota51 verify <route.tokens|replay.h5route|-> [repetitions]\n"
                 "       mota51 replay-prefix <route> [repetitions]\n"
                 "       mota51 trace-prefix <route>\n";
    return 2;
}

std::vector<std::string> load_route(std::string_view path) {
    std::ifstream file;
    if (path != "-") {
        file.open(std::string(path));
        if (!file) throw std::runtime_error("cannot open " + std::string(path));
    }
    auto& input = path == "-" ? std::cin : file;
    char buffer[8192];
    std::string contents;
    while (input) {
        input.read(buffer, sizeof(buffer));
        const auto read = static_cast<std::size_t>(input.gcount());
        if (contents.size() + read > mota51::maximum_replay_bytes) throw std::runtime_error("route is too large");
        contents.append(buffer, read);
    }
    if (input.bad()) throw std::runtime_error("failed to read " + std::string(path));
    auto route = mota51::read_replay(contents);
    if (route.size() < 2) throw std::runtime_error("route must include both startup choices");
    return route;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3 || argc > 4) return usage();
    const std::string_view cmd = argv[1];
    const bool verify = cmd == "verify";
    const bool prefix = cmd == "replay-prefix";
    const bool trace = cmd == "trace-prefix";
    if ((!verify && !prefix && !trace) || (trace && argc != 3)) return usage();

    std::uint64_t repeat = 1;
    if (argc == 4) {
        const std::string_view arg = argv[3];
        const auto parsed = std::from_chars(arg.data(), arg.data() + arg.size(), repeat);
        if (parsed.ec != std::errc{} || parsed.ptr != arg.data() + arg.size() || repeat == 0) return usage();
    }

    std::vector<std::string> route;
    try {
        route = load_route(argv[2]);
    } catch (const std::exception& error) {
        std::cerr << "Invalid replay: " << error.what() << '\n';
        return 2;
    }

    std::vector<mota51::Action> actions;
    actions.reserve(route.size());
    for (const auto& token : route) actions.push_back(mota51::decode_action(token));

    mota51::Snapshot final_state{};
    std::string_view ending;
    const auto start = std::chrono::steady_clock::now();
    for (std::uint64_t run = 0; run < repeat; ++run) {
        mota51::Game game;
        for (std::size_t index = 0; index < actions.size(); ++index) {
            if (trace) {
                const auto s = game.snapshot();
                std::cout << index << ' ' << route[index] << " floor=" << s.floor << " x=" << s.x << " y=" << s.y
                          << " hp=" << s.stats.hp << " atk=" << s.stats.attack << " def=" << s.stats.defense
                          << " gold=" << s.stats.gold << " y=" << s.yellow_keys << " b=" << s.blue_keys
                          << " r=" << s.red_keys << '\n';
            }
            const auto result = game.step(actions[index]);
            if (result != mota51::StepResult::ok) {
                const auto s = game.snapshot();
                std::cerr << (result == mota51::StepResult::unsupported ? "UNSUPPORTED" : "ILLEGAL")
                          << " action=" << index << " token=" << route[index] << " floor=" << s.floor
                          << " x=" << s.x << " y=" << s.y << " hp=" << s.stats.hp
                          << " reason=\"" << game.error() << "\"\n";
                return 1;
            }
        }
        if (verify && !game.won()) {
            std::cerr << "INCOMPLETE actions=" << actions.size() << " ";
            print_state(game.snapshot());
            return 1;
        }
        final_state = game.snapshot();
        ending = game.ending();
    }
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

    std::cout << (verify ? "VERIFIED ending=" : "PREFIX ending=") << (ending.empty() ? "NONE" : ending)
              << " actions=" << actions.size() << ' ';
    print_state(final_state);
    if (repeat > 1 && elapsed > 0.0) {
        const double rate = static_cast<double>(repeat) * static_cast<double>(actions.size()) / elapsed;
        std::cout << "BENCH runs=" << repeat << " seconds=" << elapsed << " actions_per_second=" << rate << '\n';
    }
    return 0;
}
