#include "mota51/game.hpp"
#include "mota51/replay.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mota51 {

namespace {

void require(bool condition, std::string_view message) {
    if (condition) return;
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}

std::string read_file_text(const std::string& path) {
    std::ifstream file(path);
    require(static_cast<bool>(file), "failed to open " + path);
    return {std::istreambuf_iterator<char>(file), {}};
}

std::vector<Action> decode_all(const std::vector<std::string>& tokens) {
    std::vector<Action> actions;
    actions.reserve(tokens.size());
    for (const auto& token : tokens) actions.push_back(decode_action(token));
    return actions;
}

}  // namespace

struct SweepTestAccess {
    static constexpr int cell(int x, int y) { return y * 13 + x; }
    static constexpr std::uint16_t removed_flag = 0x4000;
    static constexpr std::uint16_t hidden_flag = 0x8000;

    static Game open_room(int floor) {
        Game g;
        g.starting_choice_ = 2;
        g.floor_ = floor;
        g.position_ = cell(6, 6);
        g.stats_ = Stats{1000, 1000, 1000, 0, 0};
        g.visited_ |= std::uint64_t{1} << floor;
        g.map_[floor].fill(1);
        for (int y = 1; y <= 11; ++y)
            for (int x = 1; x <= 11; ++x) g.map_[floor][cell(x, y)] = 0;
        return g;
    }

    static void test_up_down_fly_cleared_tile() {
        // Flying onto a tile whose visible block was cleared (leaving internal
        // removed/hidden flags set) must succeed just like an empty tile.
        Game g = open_room(10);
        g.map_[11].fill(1);
        g.map_[11][cell(6, 6)] = removed_flag;
        g.map_[9].fill(1);
        g.map_[9][cell(6, 6)] = static_cast<std::uint16_t>(hidden_flag | 81);
        const int up_fly = decode_action("item:upFly").arg;
        const int down_fly = decode_action("item:downFly").arg;
        g.items_[up_fly] = 1;
        g.items_[down_fly] = 1;

        Game up_case = g;
        require(up_case.step(decode_action("item:upFly")) == StepResult::ok,
                "upFly should allow landing on a removed-flag empty cell");
        require(up_case.snapshot().floor == 11 && up_case.items_[up_fly] == 0,
                "upFly should move to target floor and consume one wing");

        Game down_case = g;
        require(down_case.step(decode_action("item:downFly")) == StepResult::ok,
                "downFly should allow landing on a hidden-flag empty cell");
        require(down_case.snapshot().floor == 9 && down_case.items_[down_fly] == 0,
                "downFly should move down and consume one wing");
    }

    static void test_item_targets_and_borders() {
        // Pickaxe and earthquake must never break outer border walls (x/y in {0, 12})
        // and must reject no-op uses without consuming the item.
        Game g = open_room(11);
        g.position_ = cell(1, 1);  // Adjacent to top (1,0) and left (0,1) border walls.
        const int pickaxe = decode_action("item:pickaxe").arg;
        const int earthquake = decode_action("item:earthquake").arg;
        const int big_key = decode_action("item:bigKey").arg;
        const int bomb = decode_action("item:bomb").arg;
        const int snow = decode_action("item:snow").arg;
        const int wine = decode_action("item:poisonWine").arg;
        g.items_[pickaxe] = 1;
        g.items_[earthquake] = 1;
        g.items_[big_key] = 1;
        g.items_[bomb] = 1;
        g.items_[snow] = 1;
        g.items_[wine] = 1;

        {
            Game t = g;
            require(t.step(decode_action("item:pickaxe")) == StepResult::illegal,
                    "pickaxe next to only border walls must be illegal");
            require(t.map_[11][cell(1, 0)] == 1 && t.map_[11][cell(0, 1)] == 1,
                    "pickaxe must not break border walls");
        }
        {
            Game t = g;
            require(t.step(decode_action("item:earthquake")) == StepResult::illegal,
                    "earthquake on a floor with only border walls must be illegal");
            require(t.map_[11][cell(0, 0)] == 1 && t.map_[11][cell(12, 12)] == 1,
                    "earthquake must not break border walls");
        }
        {
            Game t = g;
            t.map_[11][cell(2, 1)] = 1;  // Interior breakable wall.
            require(t.step(decode_action("item:pickaxe")) == StepResult::ok,
                    "pickaxe should break an adjacent interior wall");
            require(t.map_[11][cell(2, 1)] == 0 && t.map_[11][cell(1, 0)] == 1,
                    "pickaxe should only clear interior walls");
        }
        {
            Game t = g;
            require(t.step(decode_action("item:bigKey")) == StepResult::illegal,
                    "bigKey with no yellow door on floor must be illegal");
        }
        {
            Game t = g;
            require(t.step(decode_action("item:bomb")) == StepResult::illegal,
                    "bomb with no adjacent bombable enemy must be illegal");
        }
        {
            Game t = g;
            require(t.step(decode_action("item:snow")) == StepResult::illegal,
                    "snow with no adjacent lava must be illegal");
        }
        {
            Game t = g;
            const auto res = t.step(decode_action("item:poisonWine"));
            require(res == StepResult::illegal,
                    "poisonWine while unpoisoned must return illegal, not unsupported");
        }
        {
            Game t = g;
            t.poisoned_ = true;
            require(t.step(decode_action("item:poisonWine")) == StepResult::ok && !t.poisoned_,
                    "poisonWine while poisoned should cure poison");
        }
    }

    static void test_auto_clear_after_auto_event_timing() {
        // In ne26164, action 1102 kills the 2nd 33F guard and opens the Knight Sword gate via
        // autoEvent. Matching H5 timing, auto_clear must not collect the sword
        // until the subsequent move at action 1103.
        const std::string base = MOTA51_SOURCE_DIR;
        const auto tokens = read_replay(read_file_text(base + "/routes/ne26164.tokens"));
        const auto actions = decode_all(tokens);
        Game g;
        for (std::size_t i = 0; i < 1102; ++i)
            require(g.step(actions[i]) == StepResult::ok, "ne26164 prefix failed before action 1103");
        require(g.snapshot().floor == 33 && g.snapshot().stats.attack == 82,
                "33F Knight Sword should not be picked up before action 1103");
        require(g.step(actions[1102]) == StepResult::ok, "action 1103 failed");
        require(g.snapshot().stats.attack == 122,
                "33F Knight Sword should be picked up during action 1103");
    }

    static void test_replay_parsing_edge_cases() {
        // Single plain-text tokens must not be misclassified as base64 .h5route.
        for (std::string_view token : {"up", "down", "left", "right", "turn", "help"}) {
            const auto parsed = read_replay(token);
            require(parsed.size() == 1 && parsed[0] == token, "single plain token misclassified");
        }

        // Standard .h5route with trailing '=' padding must decode cleanly,
        // while non-trailing '=' padding must be rejected.
        const std::string base = MOTA51_SOURCE_DIR;
        const std::string h5 = read_file_text(base + "/routes/ne26164.h5route");
        const auto expected = read_replay(h5);
        require(expected.size() == 1902, "unexpected ne26164.h5route length");

        // Appending trailing '=' padding does not change the decoded LZ-String stream.
        const auto trimmed_end = h5.find_last_not_of(" \t\r\n");
        std::string padded = h5.substr(0, trimmed_end + 1) + "==";
        const auto from_padded = read_replay(padded);
        require(from_padded == expected, "base64 trailing '=' padding failed to decode");

        // Embedded '=' followed by non-'=' characters must fail.
        bool threw = false;
        try {
            (void)read_replay("AA=A");
        } catch (const std::runtime_error&) {
            threw = true;
        }
        require(threw, "non-trailing '=' padding should be rejected");
    }

    static void run_all() {
        test_up_down_fly_cleared_tile();
        test_item_targets_and_borders();
        test_auto_clear_after_auto_event_timing();
        test_replay_parsing_edge_cases();
    }
};

}  // namespace mota51

int main() { mota51::SweepTestAccess::run_all(); }
