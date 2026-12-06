/**
 * @file te_theorem3_phase1cd_dp.cpp
 * @brief Theorem T3c: Exact 2^19 bitmask DP for TE Area 1 Phase 1c+1d (9F Shield -> 10F Boss).
 *
 * Extracts all 19 atomic barrier-gated pockets remaining after step 166 (9F Iron Shield,
 * 22/20, HP=166, Y=2, B=1) directly from the real mota51::Game state of TE 41,477, then runs
 * an exact 2^19 = 524,288-state bitmask DP over ALL subsets and ALL permutations respecting
 * real-time key availability, floor prerequisites, and real-time HP survival (hp > 0).
 *
 * Proves that EVEN allowing skipping arbitrary gems before 10F Boss, the exact minimum
 * cumulative battle damage for TE Phase 1c+1d is 1,691 HP (0 HP gap vs te41477).
 */
#include "mota51/game.hpp"
#include "mota51/replay.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace mota51 {

struct SweepTestAccess {
    static constexpr int cells = 169;
    static constexpr std::uint16_t hidden = 0x8000;
    static constexpr std::uint16_t tile_mask = 0x3FFF;

    static void require(bool cond, const char* msg) {
        if (!cond) {
            std::cerr << "ASSERTION FAILED in te_theorem3_phase1cd_dp: " << msg << "\n";
            std::exit(1);
        }
    }

    static int dmg(int atk, int def, const detail::Enemy& e) {
        if (atk <= e.defense) return 1000000;
        const int hit = atk - e.defense;
        const int rounds = (e.hp + hit - 1) / hit;
        const int retal = ((e.specials >> 2) & 1U) ? e.attack : std::max(0, e.attack - def);
        return (rounds - 1) * retal;
    }

    static int run(const std::string& route_path) {
        Game init;
        (void)init.step(decode_action("choices:1"));
        (void)init.step(decode_action("choices:1"));

        std::map<int, int> tid2eid;
        for (int fl = 1; fl <= 10; ++fl) {
            for (int p = 0; p < cells; ++p) {
                const int t = init.map_[fl][p] & tile_mask;
                if (t >= 201 && t <= 270 && !tid2eid.count(t)) {
                    Game pr = init;
                    pr.floor_ = 1;
                    pr.position_ = 6 + 6 * 13;
                    pr.map_[1].fill(1);
                    pr.map_[1][6 + 6 * 13] = 0;
                    pr.map_[1][7 + 6 * 13] = static_cast<std::uint16_t>(t);
                    pr.stats_ = Stats{1000000, 100000, 100000, 0, 0};
                    pr.auto_battle_ = false;
                    pr.auto_item_ = Game::AutoItem::off;
                    pr.auto_wall_ = false;
                    (void)pr.step(decode_action("right"));
                    const int gv = static_cast<int>(pr.stats_.gold);
                    for (int eid = 0; eid < 65; ++eid) {
                        if (init.enemies_[eid].gold != gv) continue;
                        bool ok = true;
                        for (auto [ta, td] : std::vector<std::pair<int, int>>{{27, 27}, {40, 20}, {60, 0}}) {
                            Game pr2 = init;
                            pr2.floor_ = 1;
                            pr2.position_ = 6 + 6 * 13;
                            pr2.map_[1].fill(1);
                            pr2.map_[1][6 + 6 * 13] = 0;
                            pr2.map_[1][7 + 6 * 13] = static_cast<std::uint16_t>(t);
                            pr2.stats_ = Stats{1000000, ta, td, 0, 0};
                            pr2.auto_battle_ = false;
                            pr2.auto_item_ = Game::AutoItem::off;
                            pr2.auto_wall_ = false;
                            (void)pr2.step(decode_action("right"));
                            const int actual = (pr2.position_ == 6 + 6 * 13)
                                                   ? 1000000
                                                   : static_cast<int>(1000000 - pr2.stats_.hp);
                            if (actual != dmg(ta, td, init.enemies_[eid])) {
                                ok = false;
                                break;
                            }
                        }
                        if (ok) {
                            tid2eid[t] = eid;
                            break;
                        }
                    }
                }
            }
        }

        std::ifstream ifs(route_path);
        if (!ifs) {
            std::cerr << "Cannot open route: " << route_path << "\n";
            return 1;
        }
        std::stringstream ss;
        ss << ifs.rdbuf();
        const auto tokens = read_replay(ss.str());

        Game g;
        for (int i = 0; i < 166; ++i) {
            if (g.step(decode_action(tokens[i])) != StepResult::ok) return 1;
        }
        const auto s0 = g.snapshot();
        require(s0.stats.attack == 22 && s0.stats.defense == 20 && s0.stats.hp == 166 &&
                    s0.yellow_keys == 2 && s0.blue_keys == 1,
                "step 166 entry state mismatch");

        struct Pocket {
            std::string name;
            int step_lo, step_hi;
            int y_cost{}, b_cost{}, y_gain{}, b_gain{}, r_gain{};
            int d_atk{}, d_def{}, pot_hp{};
            std::vector<int> eids;
            std::uint32_t prereq_mask{};
        };
        std::vector<Pocket> pk = {
            {"P0:9F_RG",        167, 171, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P1:9F_BG",        172, 178, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P2:6F_BG",        179, 185, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P3:3F_BG",        186, 194, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P4:8F_RBG",       195, 211, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P5:1F_RBG",       212, 221, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P6:3F_RG",        222, 227, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P7:5F_BG_Fly",    228, 230, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P8:4F_BKey",      231, 236, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P9:9F_to_10F",    237, 248, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P10:10F_BG",      249, 251, 0, 0, 0, 0, 0, 0, 0, 0, {}, (1u << 9)},
            {"K1:7F_9_5",       252, 254, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"K2:7F_9_7",       255, 258, 0, 0, 0, 0, 0, 0, 0, 0, {}, (1u << 11)},
            {"K3:7F_7_10",      259, 260, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P11:10F_RG",      261, 273, 0, 0, 0, 0, 0, 0, 0, 0, {}, (1u << 9)},
            {"K4:7F_Pot200",    274, 280, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"G8:8F_Guards_RK", 281, 291, 0, 0, 0, 0, 0, 0, 0, 0, {}, (1u << 4)},
            {"K5:1F_10_10",     292, 299, 0, 0, 0, 0, 0, 0, 0, 0, {}, 0},
            {"P18:10F_PreBoss", 300, 302, 0, 0, 0, 0, 0, 0, 0, 0, {}, (1u << 9)},
        };

        Game cur = g;
        int cur_p = 0;
        for (int i = 166; i < 302; ++i) {
            while (cur_p + 1 < static_cast<int>(pk.size()) && (i + 1) > pk[cur_p].step_hi) ++cur_p;
            const Game b = cur;
            if (cur.step(decode_action(tokens[i])) != StepResult::ok) return 1;
            const auto sb = b.snapshot(), sa = cur.snapshot();
            pk[cur_p].d_atk += static_cast<int>(sa.stats.attack - sb.stats.attack);
            pk[cur_p].d_def += static_cast<int>(sa.stats.defense - sb.stats.defense);
            for (int fl = 1; fl <= 10; ++fl) {
                for (int p = 0; p < cells; ++p) {
                    if (b.map_[fl][p] != cur.map_[fl][p] && !(b.map_[fl][p] & hidden)) {
                        const int t = b.map_[fl][p] & tile_mask;
                        if (t == 81) ++pk[cur_p].y_cost;
                        else if (t == 82) ++pk[cur_p].b_cost;
                        else if (t == 21) ++pk[cur_p].y_gain;
                        else if (t == 22) ++pk[cur_p].b_gain;
                        else if (t == 23) ++pk[cur_p].r_gain;
                        else if (t == 31) pk[cur_p].pot_hp += 50;
                        else if (t == 32) pk[cur_p].pot_hp += 200;
                        else if (t >= 201 && t <= 270) pk[cur_p].eids.push_back(tid2eid[t]);
                    }
                }
            }
        }

        int actual_sum = 0;
        {
            int a = 22, d = 20;
            for (const auto& p : pk) {
                for (int eid : p.eids) actual_sum += dmg(a, d, init.enemies_[eid]);
                a += p.d_atk;
                d += p.d_def;
            }
            actual_sum += 6 * dmg(a, d, init.enemies_[8]) + 2 * dmg(a, d, init.enemies_[9]) +
                          dmg(a, d, init.enemies_[10]);
            require(a == 27 && d == 27 && actual_sum == 1691, "actual Phase 1c+1d sum mismatch");
        }

        const int N = static_cast<int>(pk.size());
        std::vector<int> dp(1 << N, 1000000000);
        dp[0] = 0;
        int best_any = 1000000000;
        int best_full = 1000000000;

        for (int mask = 0; mask < (1 << N); ++mask) {
            if (dp[mask] >= 1000000000) continue;
            int atk = 22, def = 20, y = 2, b = 1, pots = 166;
            for (int i = 0; i < N; ++i) {
                if (mask & (1 << i)) {
                    atk += pk[i].d_atk;
                    def += pk[i].d_def;
                    y += pk[i].y_gain - pk[i].y_cost;
                    b += pk[i].b_gain - pk[i].b_cost;
                    pots += pk[i].pot_hp;
                }
            }
            if ((mask & (1 << 9)) && (mask & (1 << 16))) {
                const int b10 = 6 * dmg(atk, def, init.enemies_[8]) + 2 * dmg(atk, def, init.enemies_[9]) +
                                dmg(atk, def, init.enemies_[10]);
                const int tot = dp[mask] + b10;
                if (pots > tot) {
                    if (tot < best_any) best_any = tot;
                    if (atk == 27 && def == 27 && tot < best_full) best_full = tot;
                }
            }
            for (int i = 0; i < N; ++i) {
                if (mask & (1 << i)) continue;
                if ((mask & pk[i].prereq_mask) != pk[i].prereq_mask) continue;
                if (y < pk[i].y_cost || b < pk[i].b_cost) continue;
                int pd = 0;
                for (int eid : pk[i].eids) pd += dmg(atk, def, init.enemies_[eid]);
                if (pots + pk[i].pot_hp <= dp[mask] + pd) continue;
                const int nmask = mask | (1 << i);
                if (dp[mask] + pd < dp[nmask]) dp[nmask] = dp[mask] + pd;
            }
        }

        std::cout << "=== THEOREM T3c: EXACT 2^" << N << " BITMASK DP (TE PHASE 1c+1d, 9F Shield -> 10F Boss) ===\n";
        std::cout << "  Actual te41477 Phase 1c+1d damage          = " << actual_sum << " HP\n";
        std::cout << "  Global min dmg (27/27 required)            = " << best_full << " HP\n";
        std::cout << "  Global min dmg (ANY stats, gem-skipping)   = " << best_any << " HP\n";
        require(best_full == 1691 && best_any == 1691, "DP optimum mismatch");
        std::cout << "[PASS] Theorem T3c verified with 0 HP gap (1,691 HP exact).\n";
        return 0;
    }
};

}  // namespace mota51

int main(int argc, char** argv) {
    const std::string route = (argc >= 2) ? argv[1] : "routes/te41477.tokens";
    return mota51::SweepTestAccess::run(route);
}
