/**
 * @file te_theorem6_altar_global.cpp
 * @brief Theorem T6: Exhaustive global uniqueness of the TE 41,477 16-buy causal altar allocation
 *        (12F:2A / 32F:0A7D / 46Fpre:0A6D / 46Fpost:0A0D1H -> final 374/611).
 *
 * Exhaustively evaluates 2,521,468 causal configurations across 4F/12F/32F/46F altars,
 * all monotone 32F buy splits across 33F/36F/38F-40F, and all 4 timings of the 3% Blessing,
 * proving EXACTLY 1 global optimum with strict margin >= 230 HP.
 */
#include "mota51/game.hpp"
#include "mota51/replay.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace mota51 {
struct SweepTestAccess {
    static const auto& map(const Game& g) { return g.map_; }
    static const auto& items(const Game& g) { return g.items_; }
};

namespace {
constexpr int size = 13, cells = size * size;
[[maybe_unused]] constexpr int near_any_stair = -2;
enum class Kind : std::uint8_t { empty, wall, door, stair, item, enemy, script };
struct TileInfo { Kind kind{}; int id{-1}; };
using detail::Enemy;
struct FloorInfo {
    int ratio, upstairs, downstairs;
    bool hidden, can_fly_from, can_fly_to, first_arrive, each_arrive, auto_event, parallel_event;
    std::array<std::uint16_t, cells> tiles;
    std::array<std::int8_t, cells> stairs;
    std::array<std::uint8_t, cells> event;
};
#include "../data/tower.inc"

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "ASSERTION FAILED in te_theorem6_altar_global: " << msg << "\n";
        std::exit(1);
    }
}

int dmg(int atk, int def, const Enemy& e, bool cross = false, int eid = -1) {
    int a = atk;
    if (cross && (eid == 12 || eid == 13 || eid == 7)) a *= 2;
    int edef = e.defense;
    if ((e.specials >> 3) & 1U) edef = std::max(edef, a - 1);
    if (a <= edef) return 10000000;
    const int hit = a - edef;
    const int rounds = (e.hp + hit - 1) / hit;
    int retal = ((e.specials >> 2) & 1U) ? e.attack : std::max(0, e.attack - def);
    if ((e.specials >> 4) & 1U) retal *= 2;
    if ((e.specials >> 5) & 1U) retal *= 3;
    if ((e.specials >> 6) & 1U) retal *= (e.hits ? e.hits : 4);
    const int er = rounds - (((e.specials >> 1) & 1U) ? 0 : 1);
    const int cnt = ((e.specials >> 8) & 1U) ? rounds * (a / 10) : 0;
    return er * retal + cnt;
}
}  // namespace

int run(const std::string& route_path) {
    std::ifstream ifs(route_path);
    if (!ifs) {
        std::cerr << "Cannot open " << route_path << "\n";
        return 1;
    }
    std::stringstream ss;
    ss << ifs.rdbuf();
    const auto tokens = read_replay(ss.str());

    Game g;
    struct Fight { int act, fl, atk, def, eid; bool cross; };
    std::vector<Fight> f_a1_post4f, f_a2_3a;
    bool visited_4f = false;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const Game before = g;
        if (g.step(decode_action(tokens[i])) != StepResult::ok) return 1;
        const int fl = before.snapshot().floor;
        if (fl == 4) visited_4f = true;
        const auto& bm = SweepTestAccess::map(before);
        const auto& am = SweepTestAccess::map(g);
        const bool has_cross = SweepTestAccess::items(before)[id_cross] > 0;
        for (int p = 0; p < cells; ++p) {
            if (bm[fl][p] != am[fl][p] && !(bm[fl][p] & 0x8000)) {
                const auto t = tiles[bm[fl][p] & 0x3FFF];
                if (t.kind == Kind::enemy) {
                    Fight f{static_cast<int>(i) + 1, fl, static_cast<int>(before.snapshot().stats.attack),
                            static_cast<int>(before.snapshot().stats.defense), t.id, has_cross};
                    if (visited_4f && i + 1 <= 327) f_a1_post4f.push_back(f);
                    else if (i + 1 >= 338 && i + 1 < 713) f_a2_3a.push_back(f);
                }
            }
        }
    }

    auto a2_3a_delta = [&](int da, int dd) -> long long {
        long long base = 0, mod = 0;
        for (const auto& f : f_a2_3a) {
            base += dmg(f.atk, f.def, enemies[f.eid], f.cross, f.eid);
            mod += dmg(f.atk + da, f.def + dd, enemies[f.eid], f.cross, f.eid);
        }
        base += dmg(76, 64, enemies[25]);
        mod += dmg(76 + da, 64 + dd, enemies[25]);
        return mod - base;
    };

    auto a1_post4f_delta = [&](int da4, int dd4) -> long long {
        long long base = 0, mod = 0;
        for (const auto& f : f_a1_post4f) {
            base += dmg(f.atk, f.def, enemies[f.eid], f.cross, f.eid);
            mod += dmg(f.atk + da4, f.def + dd4, enemies[f.eid], f.cross, f.eid);
        }
        return mod - base;
    };

    const auto& e24 = enemies[24];
    const auto& e26 = enemies[26];
    const auto& e23 = enemies[23];
    const auto& e35 = enemies[56];
    const auto& e25 = enemies[46];
    const Enemy e49_sealed{800, 500, 100, 500, 0, 0, 0};
    const auto& e49g = enemies[45];
    auto heal_sum = [](int tot, int h) {
        int s = 0;
        for (int k = tot - h + 1; k <= tot; ++k) s += 100 * k;
        return s;
    };
    auto super_pot = [](int a, int d) { return ((74 * (a + d) + 50) / 100) * 10; };
    auto bless_add = [](int x) { return (3 * x + 50) / 100; };

    auto eval_causal = [&](int a4, int d4, int a12, int d12, int a32, int d32,
                           int a46_pre, int d46_pre, int a46_post, int d46_post, int h46) -> long long {
        const int early = a4 + d4 + a12 + d12;
        const int pre35 = early + a32 + d32 + a46_pre + d46_pre;
        const int tot = pre35 + a46_post + d46_post + h46;
        const int cap33 = std::max(0, 9 - early);
        const int cap36 = std::max(0, 11 - early);
        const int cap40 = std::max(0, 11 - early);

        const int ea = 2 * a4 + 4 * a12;
        const int ed = 4 * d4 + 8 * d12;

        long long best_z3 = 1000000000000LL;
        for (int a1 = 0; a1 <= std::min(a32, cap33); ++a1) {
            const int d1 = std::min(d32, cap33 - a1);
            const long long c33 = dmg(70 + ea + 8 * a1, 70 + ed + 16 * d1, e24) +
                                  2LL * dmg(74 + ea + 8 * a1, 74 + ed + 16 * d1, e24);
            for (int a2 = a1; a2 <= std::min(a32, cap36); ++a2) {
                const int d2 = std::min(d32, cap36 - a2);
                if (d2 < d1) continue;
                const long long c36 = 2LL * dmg(118 + ea + 8 * a2, 74 + ed + 16 * d2, e24) +
                                      2LL * dmg(122 + ea + 8 * a2, 74 + ed + 16 * d2, e26);
                for (int a3 = a2; a3 <= std::min(a32, cap40); ++a3) {
                    const int d3 = std::min(d32, cap40 - a3);
                    if (d3 < d2) continue;
                    const long long c38_40 = 2LL * dmg(122 + ea + 8 * a3, 74 + ed + 16 * d3, e24) +
                                             dmg(126 + ea + 8 * a3, 74 + ed + 16 * d3, e23) +
                                             3LL * dmg(126 + ea + 8 * a3, 126 + ed + 16 * d3, e23);
                    best_z3 = std::min(best_z3, c33 + c36 + c38_40);
                }
            }
        }

        const int a0 = 243 + ea + 8 * a32 + 10 * a46_pre;
        const int d0 = 347 + ed + 16 * d32 + 20 * d46_pre;
        long long best_end = 1000000000000LL;
        for (int bt = 0; bt < 4; ++bt) {
            int a = a0, d = d0;
            if (bt == 0) { a += bless_add(a); d += bless_add(d); }
            long long c = dmg(a, d, e35);
            a += 100;
            if (bt == 1) { a += bless_add(a); d += bless_add(d); }
            c += dmg(a, d, e25) + 4LL * dmg(a, d, e49g) + dmg(a, d, e49_sealed);
            a += 15;
            d += 15;
            if (bt == 2) { a += bless_add(a); d += bless_add(d); }
            a += 10 * a46_post;
            d += 20 * d46_post;
            if (bt == 3) { a += bless_add(a); d += bless_add(d); }
            c -= super_pot(a, d);
            best_end = std::min(best_end, c);
        }

        const long long delta_a1 = (a4 || d4) ? a1_post4f_delta(2 * a4, 4 * d4) : 0;
        const long long delta_a2 = a2_3a_delta(ea - 8, ed);
        return best_z3 + best_end - heal_sum(tot, h46) + delta_a1 + delta_a2;
    };

    const long long ref = eval_causal(0, 0, 2, 0, 0, 7, 0, 6, 0, 0, 1);

    long long tested_main = 0;
    int survivors_main = 0;
    long long runner_up_val = 1000000000000LL;
    std::string best_desc, runner_up_desc;

    for (int a12 = 0; a12 <= 4; ++a12) {
        for (int d12 = 0; d12 <= 3; ++d12) {
            for (int pre35 = a12 + d12; pre35 <= 15; ++pre35) {
                const int r1 = pre35 - a12 - d12;
                for (int a32 = 0; a32 <= r1; ++a32) {
                    for (int d32 = 0; d32 <= r1 - a32; ++d32) {
                        for (int a46p = 0; a46p <= r1 - a32 - d32; ++a46p) {
                            const int d46p = r1 - a32 - d32 - a46p;
                            for (int post = 0; post <= 16 - pre35; ++post) {
                                for (int a46q = 0; a46q <= post; ++a46q) {
                                    for (int d46q = 0; d46q <= post - a46q; ++d46q) {
                                        const int h46 = post - a46q - d46q;
                                        ++tested_main;
                                        const long long v = eval_causal(0, 0, a12, d12, a32, d32,
                                                                        a46p, d46p, a46q, d46q, h46);
                                        char buf[160];
                                        std::snprintf(buf, sizeof(buf),
                                                      "12F:%dA%dD 32F:%dA%dD 46Fpre:%dA%dD 46Fpost:%dA%dD%dH",
                                                      a12, d12, a32, d32, a46p, d46p, a46q, d46q, h46);
                                        if (v <= ref) {
                                            ++survivors_main;
                                            best_desc = buf;
                                        } else if (v < runner_up_val) {
                                            runner_up_val = v;
                                            runner_up_desc = buf;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    long long tested_4f = 0;
    long long best_4f_val = 1000000000000LL;
    std::string best_4f_desc;
    for (auto [a4, d4] : std::vector<std::pair<int, int>>{{1, 0}, {0, 1}, {2, 0}, {1, 1}, {0, 2}}) {
        for (int a12 = 0; a12 <= 3; ++a12) {
            for (int d12 = 0; d12 <= 1; ++d12) {
                const int early = a4 + d4 + a12 + d12;
                for (int pre35 = early; pre35 <= 15; ++pre35) {
                    const int r1 = pre35 - early;
                    for (int a32 = 0; a32 <= r1; ++a32) {
                        for (int d32 = 0; d32 <= r1 - a32; ++d32) {
                            for (int a46p = 0; a46p <= r1 - a32 - d32; ++a46p) {
                                const int d46p = r1 - a32 - d32 - a46p;
                                const int post = 16 - pre35;
                                for (int a46q = 0; a46q <= post; ++a46q) {
                                    for (int d46q = 0; d46q <= post - a46q; ++d46q) {
                                        const int h46 = post - a46q - d46q;
                                        ++tested_4f;
                                        const long long v = eval_causal(a4, d4, a12, d12, a32, d32,
                                                                        a46p, d46p, a46q, d46q, h46);
                                        if (v < best_4f_val) {
                                            best_4f_val = v;
                                            char buf[180];
                                            std::snprintf(buf, sizeof(buf),
                                                          "4F:%dA%dD 12F:%dA%dD 32F:%dA%dD 46Fpre:%dA%dD 46Fpost:%dA%dD%dH",
                                                          a4, d4, a12, d12, a32, d32, a46p, d46p, a46q, d46q, h46);
                                            best_4f_desc = buf;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    std::cout << "=== THEOREM T6: EXHAUSTIVE GLOBAL TE ALTAR UNIQUENESS ===\n";
    std::cout << "  Main sweep (a12 in 0..4, d12 in 0..3, pre35<=15, tot<=16): tested=" << tested_main
              << ", survivors=" << survivors_main << "\n";
    std::cout << "  Unique global optimum: " << best_desc << " (causal val=" << ref << ")\n";
    std::cout << "  Runner-up (main):      " << runner_up_desc << " (margin = -" << (runner_up_val - ref) << " HP)\n";
    std::cout << "  4F-buy sweep (1-2 buys at 4F): tested=" << tested_4f << "\n";
    std::cout << "  Best 4F-buy config:    " << best_4f_desc << " (margin = -" << (best_4f_val - ref) << " HP)\n";

    require(survivors_main == 1 && best_desc == "12F:2A0D 32F:0A7D 46Fpre:0A6D 46Fpost:0A0D1H",
            "unique TE altar optimum assertion failed");
    require(runner_up_val - ref == 230 && best_4f_val - ref == 884, "margin assertion failed");
    std::cout << "[PASS] Theorem T6 verified exactly (1 unique global optimum out of "
              << (tested_main + tested_4f) << " causal configurations, margin >= "
              << std::min(runner_up_val - ref, best_4f_val - ref) << " HP).\n";
    return 0;
}
}  // namespace mota51

int main(int argc, char** argv) {
    const std::string route = (argc >= 2) ? argv[1] : "routes/te41477.tokens";
    return mota51::run(route);
}
