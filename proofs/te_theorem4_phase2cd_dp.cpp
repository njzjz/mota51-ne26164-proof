/**
 * @file te_theorem4_phase2cd_dp.cpp
 * @brief Theorem T4c: Exact 2^20 bitmask DP for TE Area 2 Phase 2c+2d + 20F Boss (act 483..675).
 *
 * Extracts all 19 atomic barrier-gated pockets remaining after step 482 (11F Silver Shield,
 * 60/52, HP=987, Y=6, B=1, G=307) directly from the real mota51::Game state of TE 41,477,
 * plus virtual pocket P19 (3F free potion +50 HP / 0 net YK), and runs an exact
 * 2^20 = 1,048,576-state bitmask DP over ALL subsets and ALL permutations respecting
 * real-time key availability, gold (800 G 12F Red Key), floor prerequisites, and HP > 0.
 *
 * Proves exact 0 HP gap vs te41477 (2,982 HP exact).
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
#include <tuple>
#include <vector>

namespace mota51 {

struct SweepTestAccess {
    static constexpr int cells = 169;
    static constexpr std::uint16_t hidden = 0x8000;
    static constexpr std::uint16_t tile_mask = 0x3FFF;

    static void require(bool cond, const char* msg) {
        if (!cond) {
            std::cerr << "ASSERTION FAILED in te_theorem4_phase2cd_dp: " << msg << "\n";
            std::exit(1);
        }
    }

    static int real_dmg(const Game& init, int tile_id, int atk, int def, bool cross) {
        Game pr = init;
        pr.floor_ = 1;
        pr.position_ = 6 + 6 * 13;
        pr.map_[1].fill(1);
        pr.map_[1][6 + 6 * 13] = 0;
        pr.map_[1][7 + 6 * 13] = static_cast<std::uint16_t>(tile_id);
        pr.stats_ = Stats{1000000, atk, def, 0, 0};
        if (cross) pr.items_[decode_action("item:cross").arg] = 1;
        pr.auto_battle_ = false;
        pr.auto_item_ = Game::AutoItem::off;
        pr.auto_wall_ = false;
        (void)pr.step(decode_action("right"));
        return (pr.position_ == 6 + 6 * 13) ? 1000000 : static_cast<int>(1000000 - pr.stats_.hp);
    }

    static int run(const std::string& route_path) {
        Game init;
        (void)init.step(decode_action("choices:1"));
        (void)init.step(decode_action("choices:1"));
        std::map<std::tuple<int, int, int, bool>, int> dcache;
        auto get_dmg = [&](int tid, int atk, int def, bool cross) -> int {
            auto key = std::make_tuple(tid, atk, def, cross);
            if (auto it = dcache.find(key); it != dcache.end()) return it->second;
            return dcache[key] = real_dmg(init, tid, atk, def, cross);
        };

        std::ifstream ifs(route_path);
        if (!ifs) {
            std::cerr << "Cannot open " << route_path << "\n";
            return 1;
        }
        std::stringstream ss;
        ss << ifs.rdbuf();
        const auto tokens = read_replay(ss.str());

        Game g;
        for (int i = 0; i < 482; ++i) {
            if (g.step(decode_action(tokens[i])) != StepResult::ok) return 1;
        }
        const auto s0 = g.snapshot();
        require(s0.stats.attack == 60 && s0.stats.defense == 52 && s0.stats.hp == 987 &&
                    s0.yellow_keys == 6 && s0.blue_keys == 1 && s0.stats.gold == 307,
                "step 482 entry state mismatch");

        struct EnemyEvent {
            int tid;
            int da_before;
            int dd_before;
            bool cross_before;
        };
        struct Pocket {
            std::string name;
            int step_lo, step_hi;
            int y_cost{}, b_cost{}, y_gain{}, b_gain{}, r_gain{};
            int d_atk{}, d_def{}, pot_hp{}, gold_delta{};
            bool gives_cross{};
            std::vector<EnemyEvent> fights;
            std::uint32_t prereq_mask{};
        };
        std::vector<Pocket> pk = {
            {"P0:15F_BG",        483, 487, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P1:12F_BG",        488, 493, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P2:12F_RG",        494, 503, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P3:11F_RG",        504, 516, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P4:17F_to_18F",    517, 527, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P5:18F_to_19F",    528, 535, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 4)},
            {"P6:19F_to_20F",    536, 554, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 5)},
            {"P7:16F_BKey",      555, 562, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P8:20F_RBG",       563, 573, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 6)},
            {"P9:12F_BKey",      574, 578, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P10:18F_RG",       579, 598, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 5)},
            {"P11:19F_RG",       599, 611, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 6)},
            {"P12:17F16F_keys",  612, 618, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 6)},
            {"P13:15F_BKey_Pr",  619, 624, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 0)},
            {"P14:15F_Pot400",   625, 629, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P15:11F_Pot400",   630, 634, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P16:12F_RedKey",   635, 647, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
            {"P17:19F_Cross",    648, 657, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, (1u << 5)},
            {"P18:14F_Pot100Z",  658, 664, 0, 0, 0, 0, 0, 0, 0, 0, 0, false, {}, 0},
        };

        auto ratio_of = [](int fl) { return fl == 0 ? 0 : (fl - 1) / 10 + 1; };
        const int cross_idx = decode_action("item:cross").arg;
        Game cur = g;
        int cur_p = 0;
        for (int i = 482; i < 664; ++i) {
            while (cur_p + 1 < static_cast<int>(pk.size()) && (i + 1) > pk[cur_p].step_hi) ++cur_p;
            const Game b = cur;
            if (cur.step(decode_action(tokens[i])) != StepResult::ok) return 1;
            const auto sb = b.snapshot(), sa = cur.snapshot();
            const int da_before = pk[cur_p].d_atk;
            const int dd_before = pk[cur_p].d_def;
            const bool cr_before = pk[cur_p].gives_cross;
            pk[cur_p].d_atk += static_cast<int>(sa.stats.attack - sb.stats.attack);
            pk[cur_p].d_def += static_cast<int>(sa.stats.defense - sb.stats.defense);
            pk[cur_p].gold_delta += static_cast<int>(sa.stats.gold - sb.stats.gold);
            if (cur.items_[cross_idx] > b.items_[cross_idx]) pk[cur_p].gives_cross = true;
            if (sa.red_keys > sb.red_keys) pk[cur_p].r_gain += (sa.red_keys - sb.red_keys);
            int step_pot = 0;
            std::vector<int> step_enemies;
            for (int fl = 1; fl <= 20; ++fl) {
                for (int p = 0; p < cells; ++p) {
                    if (b.map_[fl][p] != cur.map_[fl][p] && !(b.map_[fl][p] & hidden)) {
                        const int t = b.map_[fl][p] & tile_mask;
                        const int r = ratio_of(fl);
                        if (t == 81) ++pk[cur_p].y_cost;
                        else if (t == 82) ++pk[cur_p].b_cost;
                        else if (t == 21) ++pk[cur_p].y_gain;
                        else if (t == 22) ++pk[cur_p].b_gain;
                        else if (t == 31) { pk[cur_p].pot_hp += 50 * r; step_pot += 50 * r; }
                        else if (t == 32) { pk[cur_p].pot_hp += 200 * r; step_pot += 200 * r; }
                        else if (t >= 201 && t <= 270) step_enemies.push_back(t);
                    }
                }
            }
            const int step_dmg = step_pot - static_cast<int>(sa.stats.hp - sb.stats.hp);
            int dmg_pre = 0;
            for (int t : step_enemies)
                dmg_pre += get_dmg(t, static_cast<int>(sb.stats.attack), static_cast<int>(sb.stats.defense),
                                   b.items_[cross_idx] > 0);
            for (int t : step_enemies) {
                const bool is_post_sweep =
                    (dmg_pre != step_dmg) &&
                    (get_dmg(t, static_cast<int>(sa.stats.attack), static_cast<int>(sa.stats.defense),
                             cur.items_[cross_idx] > 0) == 0);
                pk[cur_p].fights.push_back({
                    t,
                    is_post_sweep ? pk[cur_p].d_atk : da_before,
                    is_post_sweep ? pk[cur_p].d_def : dd_before,
                    is_post_sweep ? pk[cur_p].gives_cross : cr_before,
                });
            }
        }
        // Virtual free pocket P19: 3F(11,7) +50 HP (net 0 YK, +5 G, 0 enemies).
        pk.push_back({"P19:3F_FreePot50", 0, 0, 1, 0, 1, 0, 0, 0, 0, 50, 5, false, {}, 0});

        const int vamp_tid = 208;
        require(get_dmg(vamp_tid, 70, 58, true) == 705, "20F Vampire damage mismatch");

        int te_act = 0;
        {
            int atk = 60, def = 52;
            bool cr = false;
            for (int i = 0; i <= 18; ++i) {
                for (const auto& f : pk[i].fights)
                    te_act += get_dmg(f.tid, atk + f.da_before, def + f.dd_before, cr || f.cross_before);
                atk += pk[i].d_atk;
                def += pk[i].d_def;
                if (pk[i].gives_cross) cr = true;
            }
            te_act += get_dmg(vamp_tid, atk, def, cr);
            require(atk == 70 && def == 58 && cr && te_act == 2982, "actual Phase 2c+2d sum mismatch");
        }

        const int N = static_cast<int>(pk.size());
        std::vector<int> dp(1 << N, 1000000000);
        dp[0] = 0;
        int best_dmg = 1000000000;

        for (int mask = 0; mask < (1 << N); ++mask) {
            if (dp[mask] >= 1000000000) continue;
            int atk = 60, def = 52, y = 6, b = 1, pots = 987, gold = 307;
            bool cross = false, has_r = false;
            for (int i = 0; i < N; ++i) {
                if (mask & (1 << i)) {
                    atk += pk[i].d_atk;
                    def += pk[i].d_def;
                    y += pk[i].y_gain - pk[i].y_cost;
                    b += pk[i].b_gain - pk[i].b_cost;
                    pots += pk[i].pot_hp;
                    gold += pk[i].gold_delta;
                    if (pk[i].gives_cross) cross = true;
                    if (pk[i].r_gain) has_r = true;
                }
            }
            const int hp = pots - dp[mask];
            if ((mask & (1 << 6)) && has_r) {
                const int bd = get_dmg(vamp_tid, atk, def, cross);
                if (hp > bd && dp[mask] + bd < best_dmg) best_dmg = dp[mask] + bd;
            }
            for (int i = 0; i < N; ++i) {
                if (mask & (1 << i)) continue;
                if ((mask & pk[i].prereq_mask) != pk[i].prereq_mask) continue;
                if (y < pk[i].y_cost || b < pk[i].b_cost) continue;
                if (i == 16 && gold + pk[i].gold_delta < 0) continue;
                int d = 0;
                for (const auto& f : pk[i].fights)
                    d += get_dmg(f.tid, atk + f.da_before, def + f.dd_before, cross || f.cross_before);
                if (hp + pk[i].pot_hp <= d) continue;
                const int nmask = mask | (1 << i);
                if (dp[mask] + d < dp[nmask]) dp[nmask] = dp[mask] + d;
            }
        }

        std::cout << "=== THEOREM T4c: EXACT 2^" << N << " BITMASK DP (TE PHASE 2c+2d + 20F BOSS) ===\n";
        std::cout << "  Actual te41477 Phase 2c+2d + 20F Boss dmg = " << te_act << " HP\n";
        std::cout << "  Global min dmg (ANY subset & permutation) = " << best_dmg << " HP\n";
        require(best_dmg == 2982, "DP optimum mismatch");
        std::cout << "[PASS] Theorem T4c verified with 0 HP gap (2,982 HP exact).\n";
        return 0;
    }
};

}  // namespace mota51

int main(int argc, char** argv) {
    const std::string route = (argc >= 2) ? argv[1] : "routes/te41477.tokens";
    return mota51::SweepTestAccess::run(route);
}
