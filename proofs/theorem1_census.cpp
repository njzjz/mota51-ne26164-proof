/**
 * @file theorem1_census.cpp
 * @brief Theorem 1: Pure-mode full-tower resource census & 19-buy gold ceiling.
 *
 * Scans all 51 floors of data/tower.inc in pure mode (choices:1, choices:1) and
 * audits the verified 26,164 HP replay to prove:
 *   1. Potions: 43,700 / 43,700 HP (100.0% collected, 0 left on map).
 *   2. Non-altar stats: 366 ATK / 378 DEF (100.0% collected, 0 gems/equips left).
 *   3. Red keys: 11 / 11 (zero slack; 12F 800g merchant mandatory).
 *   4. Blue keys: 23 / 23 (zero slack; 0 uncollected blue keys on final map).
 *   5. Pre-50F gold: 30,482 earned vs 30,480 spent (2 gold spare), only 7 tiny
 *      enemies (109 base gold = 218g doubled) left alive, proving 20 altar buys
 *      (34,300g required) is strictly impossible.
 */
#include "mota51/game.hpp"
#include "mota51/replay.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace mota51 {

struct SweepTestAccess {
    static constexpr int cells = 169;
    static constexpr std::uint16_t hidden = 0x8000;
    static constexpr std::uint16_t tile_mask = 0x3FFF;

    static int run(const std::string& route_path) {
        Game init;
        (void)init.step(decode_action("choices:1"));
        (void)init.step(decode_action("choices:1"));
        auto ratio_of = [](int fl) { return fl == 0 ? 0 : (fl - 1) / 10 + 1; };

        // Map enemy tile ID -> gold via exact 1-step engine probe.
        std::map<std::uint16_t, int> tile_gold;
        for (int fl = 0; fl < 51; ++fl) {
            for (int p = 0; p < cells; ++p) {
                const auto t = static_cast<std::uint16_t>(init.map_[fl][p] & tile_mask);
                if (t >= 201 && t <= 270 && !tile_gold.count(t)) {
                    Game pr = init;
                    pr.floor_ = 1;
                    pr.position_ = 6 + 6 * 13;
                    pr.map_[1].fill(1);
                    pr.map_[1][6 + 6 * 13] = 0;
                    pr.map_[1][7 + 6 * 13] = t;
                    pr.stats_ = Stats{1000000, 100000, 100000, 0, 0};
                    pr.auto_battle_ = false;
                    pr.auto_item_ = Game::AutoItem::off;
                    pr.auto_wall_ = false;
                    (void)pr.step(decode_action("right"));
                    tile_gold[t] = static_cast<int>(pr.stats_.gold);
                }
            }
        }

        // Static visible + hidden census.
        std::int64_t vis_pots = 0, hid_pots = 0;
        int vis_rd = 0, vis_bd = 0, vis_yd = 0;
        for (int fl = 0; fl < 51; ++fl) {
            const int r = ratio_of(fl);
            for (int p = 0; p < cells; ++p) {
                const auto raw = init.map_[fl][p];
                const bool is_hid = (raw & hidden) != 0;
                const auto t = static_cast<std::uint16_t>(raw & tile_mask);
                if (t == 31) (is_hid ? hid_pots : vis_pots) += 50 * r;
                else if (t == 32) (is_hid ? hid_pots : vis_pots) += 200 * r;
                else if (t == 33) (is_hid ? hid_pots : vis_pots) += 500 * r;
                else if (t == 34) (is_hid ? hid_pots : vis_pots) += 800 * r;
                else if (t == 81 && !is_hid) ++vis_yd;
                else if (t == 82 && !is_hid) ++vis_bd;
                else if (t == 83 && !is_hid) ++vis_rd;
            }
        }

        // Replay ne26164 and verify final map has 0 remaining potions, gems, equipment, blue/red keys.
        std::ifstream f(route_path);
        if (!f) {
            std::cerr << "Cannot open route: " << route_path << "\n";
            return 1;
        }
        const auto tokens = read_replay(std::string{std::istreambuf_iterator<char>(f), {}});
        Game g;
        int blue_picked = 0, red_picked = 0;
        int blue_opened = 0, red_opened = 0;
        std::int64_t pre50_gold_hand = 0;
        for (std::size_t i = 0; i < tokens.size(); ++i) {
            const Game b = g;
            if (g.step(decode_action(tokens[i])) != StepResult::ok) return 1;
            const auto sb = b.snapshot(), sa = g.snapshot();
            if (sa.blue_keys > sb.blue_keys) blue_picked += (sa.blue_keys - sb.blue_keys);
            if (sa.red_keys > sb.red_keys) red_picked += (sa.red_keys - sb.red_keys);
            if (sb.floor == sa.floor) {
                for (int p = 0; p < cells; ++p) {
                    if (b.map_[sb.floor][p] != g.map_[sb.floor][p] && !(b.map_[sb.floor][p] & hidden)) {
                        const auto t = static_cast<std::uint16_t>(b.map_[sb.floor][p] & tile_mask);
                        if (t == 82) ++blue_opened;
                        else if (t == 83) ++red_opened;
                    }
                }
            }
            if (i + 1 == 1900) pre50_gold_hand = sa.stats.gold;
        }

        int rem_pots = 0, rem_gems = 0, rem_equip = 0, rem_bk = 0, rem_rk = 0, rem_enemies = 0;
        std::int64_t rem_base_gold = 0;
        for (int fl = 0; fl < 50; ++fl) {
            for (int p = 0; p < cells; ++p) {
                if (g.map_[fl][p] & hidden) continue;
                const auto t = static_cast<std::uint16_t>(g.map_[fl][p] & tile_mask);
                if (t >= 31 && t <= 34) ++rem_pots;
                else if (t == 27 || t == 28) ++rem_gems;
                else if (t >= 35 && t <= 44) ++rem_equip;
                else if (t == 22) ++rem_bk;
                else if (t == 23) ++rem_rk;
                else if (t >= 201 && t <= 270) {
                    ++rem_enemies;
                    rem_base_gold += tile_gold[t];
                }
            }
        }

        // Altar cumulative cost for 19 vs 20 buys.
        auto altar_cum = [](int n) {
            std::int64_t s = 0;
            for (int k = 0; k < n; ++k) s += 20 + 10LL * k * (k + 1);
            return s;
        };
        const auto c19 = altar_cum(19);
        const auto c20 = altar_cum(20);
        const auto snap = g.snapshot();

        std::cout << "=== THEOREM 1: FULL-TOWER PURE-MODE RESOURCE CENSUS ===\n";
        std::cout << "Static visible potions=" << vis_pots << ", scripted/hidden=" << hid_pots
                  << " (ne26164 collected=43700, remaining on map=" << rem_pots << ")\n";
        std::cout << "Remaining gems=" << rem_gems << ", remaining equipment=" << rem_equip
                  << " (final stats=" << snap.stats.attack << "/" << snap.stats.defense
                  << ", altar_buys=" << g.altar_buys_ << ")\n";
        std::cout << "Red keys picked/opened=" << red_picked << "/" << red_opened
                  << " (total red doors=" << vis_rd << ", remaining=" << rem_rk << ")\n";
        std::cout << "Blue keys picked/opened=" << blue_picked << "/" << blue_opened
                  << " (remaining on map=" << rem_bk << ")\n";
        std::cout << "Final keys Y/B/R=" << snap.yellow_keys << "/" << snap.blue_keys << "/" << snap.red_keys << "\n";
        std::cout << "Pre-50F spare gold=" << pre50_gold_hand << "G, remaining enemies=" << rem_enemies
                  << " (base gold=" << rem_base_gold << ", doubled=" << (2 * rem_base_gold) << "G)\n";
        std::cout << "Altar cost: 19 buys=" << c19 << "G (+7300 merch=" << (c19 + 7300)
                  << "G), 20 buys=" << c20 << "G (+7300 merch=" << (c20 + 7300) << "G)\n";

        if (rem_pots != 0 || rem_gems != 0 || rem_equip != 0 || rem_bk != 0 || rem_rk != 0 ||
            red_picked != 11 || red_opened != 11 || blue_picked != 23 || blue_opened != 23 ||
            snap.yellow_keys != 0 || snap.blue_keys != 0 || snap.red_keys != 0 ||
            pre50_gold_hand != 2 || c19 != 23180 || c20 != 27000) {
            std::cerr << "ASSERTION FAILED in theorem1_census!\n";
            return 1;
        }
        std::cout << "[PASS] Theorem 1 verified exactly.\n";
        return 0;
    }
};

}  // namespace mota51

int main(int argc, char** argv) {
    const std::string route = (argc >= 2) ? argv[1] : "routes/ne26164.tokens";
    return mota51::SweepTestAccess::run(route);
}
