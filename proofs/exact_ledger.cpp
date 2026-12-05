/**
 * @file exact_ledger.cpp
 * @brief Lemma 1: Exact zero-cancellation HP conservation ledger for ne26164.
 *
 * Replays the verified NE 26,164 HP route step-by-step while explicitly tracking
 * map potion pickups (which can occur on the same step as battles via auto_clear),
 * merchant heals (45F +2000), superPotion doubling (+6960), and altar HP buys
 * (#15..#19 = +8500). Proves the exact conservation identity:
 *
 *   400 (2F prison reset) + 43,700 (all potions) + 17,460 (other heals)
 *     - 35,396 (true cumulative damage) = 26,164 HP.
 */
#include "mota51/game.hpp"
#include "mota51/replay.hpp"

#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace mota51 {

struct SweepTestAccess {
    static constexpr int cells = 169;
    static constexpr std::uint16_t hidden = 0x8000;
    static constexpr std::uint16_t tile_mask = 0x3FFF;
    static constexpr std::uint16_t vis(std::uint16_t raw) { return (raw & hidden) ? 0 : (raw & tile_mask); }

    static int run(const std::string& route_path) {
        std::ifstream f(route_path);
        if (!f) {
            std::cerr << "Cannot open route: " << route_path << "\n";
            return 1;
        }
        const auto tokens = read_replay(std::string{std::istreambuf_iterator<char>(f), {}});
        auto ratio_of = [](int fl) { return fl == 0 ? 0 : (fl - 1) / 10 + 1; };

        struct Phase {
            std::string name;
            int end_step;
            std::int64_t true_dmg{};
            std::int64_t potion_heal{};
            std::int64_t other_heal{};
            int events{};
        };
        std::vector<Phase> phases = {
            {"1a: Prison -> 5F Iron Sword", 59},
            {"1b: 5F Sword -> 9F Iron Shield", 150},
            {"1c: 9F Shield -> 27/27 (pre-8F guards)", 283},
            {"1d: 8F Guards + 10F Boss", 334},
            {"2a: 11F -> 17F Silver Sword", 421},
            {"2b: 17F Sword -> 11F Silver Shield", 443},
            {"2c: 11F Shield -> 19F Cross (pre-vamp)", 743},
            {"2d: 20F Vampire", 750},
            {"3a: 31F -> 32F Altar", 800},
            {"3b: 32F Altar -> 33F Knight Sword", 1103},
            {"3c: 33F Sword -> 38F Knight Shield", 1275},
            {"3d: 38F Shield -> 41F (pre-pincer)", 1369},
            {"4a: 41F Pincer Halving", 1370},
            {"4b: 41F -> 44F Sacred Shield (42F+45F)", 1453},
            {"4c: 44F Shield -> 50F pre-boss (41F/35F/25F)", 1900},
            {"5:  50F Unsealed Red King", 1902},
        };

        Game g;
        std::size_t pidx = 0;
        std::int64_t total_dmg = 0, total_pot = 0, total_oth = 0;

        for (std::size_t i = 0; i < tokens.size(); ++i) {
            while (pidx + 1 < phases.size() && static_cast<int>(i + 1) > phases[pidx].end_step) ++pidx;
            const auto b = g.snapshot();
            const auto before_map = g.map_[b.floor];
            const int before_altar = g.altar_buys_;
            const std::uint64_t before_merch = g.merchant_sold_;
            const auto act = decode_action(tokens[i]);
            if (g.step(act) != StepResult::ok) {
                std::cerr << "Step failed at " << (i + 1) << ": " << g.error() << "\n";
                return 1;
            }
            const auto a = g.snapshot();

            // 2F prison event resets HP from 1000 to 400 (fixed story baseline, not battle damage).
            if (b.floor == 3 && a.floor == 2 && a.stats.hp == 400 && b.stats.hp == 1000) continue;

            std::int64_t pot_h = 0, oth_h = 0;
            if (a.floor == b.floor) {
                const int r = ratio_of(b.floor);
                for (int p = 0; p < cells; ++p) {
                    const auto t0 = vis(before_map[p]);
                    const auto t1 = vis(g.map_[b.floor][p]);
                    if (t0 != 0 && t1 == 0) {
                        if (t0 == 31) pot_h += 50 * r;
                        else if (t0 == 32) pot_h += 200 * r;
                        else if (t0 == 33) pot_h += 500 * r;
                        else if (t0 == 34) pot_h += 800 * r;
                    }
                }
            }
            if (g.altar_buys_ > before_altar && act.arg == 0) oth_h += 100 * g.altar_buys_;
            if (g.merchant_sold_ != before_merch && b.floor == 45) oth_h += 2000;
            if (tokens[i] == "item:superPotion") oth_h += (a.stats.hp - b.stats.hp);

            const std::int64_t step_dmg = (b.stats.hp + pot_h + oth_h) - a.stats.hp;
            if (step_dmg > 0) {
                phases[pidx].true_dmg += step_dmg;
                ++phases[pidx].events;
                total_dmg += step_dmg;
            }
            phases[pidx].potion_heal += pot_h;
            phases[pidx].other_heal += oth_h;
            total_pot += pot_h;
            total_oth += oth_h;
        }

        std::cout << "=== LEMMA 1: EXACT ZERO-CANCELLATION CONSERVATION LEDGER ===\n";
        std::cout << std::left << std::setw(46) << "Phase" << std::right
                  << std::setw(8) << "TrueDmg" << std::setw(9) << "PotHeal"
                  << std::setw(9) << "OthHeal" << std::setw(7) << "Events" << "\n";
        std::cout << std::string(79, '-') << "\n";
        for (const auto& p : phases) {
            std::cout << std::left << std::setw(46) << p.name << std::right
                      << std::setw(8) << p.true_dmg << std::setw(9) << p.potion_heal
                      << std::setw(9) << p.other_heal << std::setw(7) << p.events << "\n";
        }
        std::cout << std::string(79, '-') << "\n";
        const std::int64_t reconstructed = 400 + total_pot + total_oth - total_dmg;
        const std::int64_t actual = g.snapshot().stats.hp;
        std::cout << "Identity: 400 + " << total_pot << " + " << total_oth << " - " << total_dmg
                  << " = " << reconstructed << " (verified final HP: " << actual << ")\n";

        if (!g.won() || reconstructed != 26164 || actual != 26164 || total_pot != 43700 || total_oth != 17460 || total_dmg != 35396) {
            std::cerr << "ASSERTION FAILED in exact_ledger!\n";
            return 1;
        }
        std::cout << "[PASS] Lemma 1 verified exactly.\n";
        return 0;
    }
};

}  // namespace mota51

int main(int argc, char** argv) {
    const std::string route = (argc >= 2) ? argv[1] : "routes/ne26164.tokens";
    return mota51::SweepTestAccess::run(route);
}
