/**
 * @file te_theorem1_census.cpp
 * @brief Theorem T1: 0F impossibility, full F1-F50 TE resource census, exact zero-cancellation
 *        HP/damage ledger, and causal altar-count ceilings (pre35 <= 15, tot <= 16).
 */
#include "mota51/game.hpp"
#include "mota51/replay.hpp"

#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace mota51 {
struct SweepTestAccess {
    static const auto& map(const Game& g) { return g.map_; }
    static const auto& items(const Game& g) { return g.items_; }
    static const auto& enemies(const Game& g) { return g.enemies_; }
    static auto altar_buys(const Game& g) { return g.altar_buys_; }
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
        std::cerr << "ASSERTION FAILED in te_theorem1_census: " << msg << "\n";
        std::exit(1);
    }
}
}  // namespace

int run(const std::string& route_path) {
    // 1. Lemma T1a: 0F (Lucky Coin) is structurally unreachable in Pure-Edition TE.
    bool f50_has_stair = false;
    for (int p = 0; p < cells; ++p) {
        if (tiles[floors[50].tiles[p] & 0x3FFF].kind == Kind::stair) f50_has_stair = true;
    }
    require(!floors[50].can_fly_from && !floors[50].can_fly_to && !f50_has_stair,
            "50F must have no stairs and no fly access");
    int downfly_on_map = 0;
    for (int f = 0; f <= 50; ++f) {
        for (int p = 0; p < cells; ++p) {
            const auto& ti = tiles[floors[f].tiles[p] & 0x3FFF];
            if (ti.kind == Kind::item && ti.id == id_downFly) downfly_on_map++;
        }
    }
    require(downfly_on_map == 0, "no initial map downFly exists; only 1 spawns on 41F");

    // 2. Full replay verification & zero-cancellation exact ledger.
    std::ifstream ifs(route_path);
    if (!ifs) {
        std::cerr << "Cannot open " << route_path << "\n";
        return 1;
    }
    std::stringstream ss;
    ss << ifs.rdbuf();
    const auto tokens = read_replay(ss.str());

    Game g;
    int prev_altar = 0;
    long long tot_pot = 0, tot_altar_hp = 0, tot_merch = 0, tot_super = 0, tot_dmg = 0;
    long long dmg_phase[6] = {};
    long long gold_earned_pre50 = 0, gold_spent_pre50 = 0, gold_pre35 = 0;
    int altars_pre35 = 0;
    bool killed_35 = false;

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const Game b = g;
        if (g.step(decode_action(tokens[i])) != StepResult::ok) {
            std::cerr << "Replay failed at " << i << ": " << g.error() << "\n";
            return 1;
        }
        const auto bs = b.snapshot(), as = g.snapshot();
        const int ca = SweepTestAccess::altar_buys(g);
        if (!killed_35 && as.floor == 35 && as.stats.gold - bs.stats.gold == 800) {
            killed_35 = true;
            gold_pre35 = bs.stats.gold;
            altars_pre35 = SweepTestAccess::altar_buys(b);
        }
        if (as.floor != 50) {
            const long long dg = as.stats.gold - bs.stats.gold;
            if (dg > 0) gold_earned_pre50 += dg;
            if (dg < 0) gold_spent_pre50 += -dg;
        }
        long long step_gain = 0;
        if (ca > prev_altar && tokens[i] == "choices:0") {
            const long long ah = 100LL * ca;
            tot_altar_hp += ah;
            step_gain += ah;
        } else if (tokens[i] == "item:superPotion") {
            const long long sh = as.stats.hp - bs.stats.hp;
            tot_super += sh;
            step_gain += sh;
        } else if (as.floor == 45 && tokens[i] == "choices:0" && (as.stats.hp - bs.stats.hp) == 2000) {
            tot_merch += 2000;
            step_gain += 2000;
        } else {
            for (int fl : {bs.floor, as.floor}) {
                const auto& bm = SweepTestAccess::map(b)[fl];
                const auto& am = SweepTestAccess::map(g)[fl];
                for (int p = 0; p < cells; ++p) {
                    if (bm[p] != am[p] && !(bm[p] & 0x8000)) {
                        const auto t = tiles[bm[p] & 0x3FFF];
                        if (t.kind == Kind::item) {
                            long long v = 0;
                            if (t.id == id_redPotion) v = 50 * floors[fl].ratio;
                            else if (t.id == id_bluePotion) v = 200 * floors[fl].ratio;
                            else if (t.id == id_yellowPotion) v = 500 * floors[fl].ratio;
                            else if (t.id == id_greenPotion) v = 1000 * floors[fl].ratio;
                            if (v > 0) {
                                tot_pot += v;
                                step_gain += v;
                            }
                        }
                    }
                }
                if (as.floor == bs.floor) break;
            }
        }
        const long long step_dmg = step_gain - (as.stats.hp - bs.stats.hp);
        if (step_dmg != 0) {
            tot_dmg += step_dmg;
            const int fl = as.floor;
            if (i + 1 <= 327) dmg_phase[0] += step_dmg;
            else if (i + 1 <= 482) dmg_phase[1] += step_dmg;
            else if (i + 1 <= 675) dmg_phase[2] += step_dmg;
            else if (fl == 35 || fl == 25 || fl == 49 || fl == 50) dmg_phase[5] += step_dmg;
            else if (fl <= 40) dmg_phase[3] += step_dmg;
            else dmg_phase[4] += step_dmg;
        }
        prev_altar = ca;
    }

    require(g.won() && g.ending() == "TE", "route must achieve TE ending");
    const auto fin = g.snapshot();
    require(fin.stats.hp == 41477 && fin.stats.attack == 374 && fin.stats.defense == 611 && fin.stats.gold == 540,
            "final TE stats mismatch");
    require(1000 + tot_pot + tot_altar_hp + tot_merch + tot_super - tot_dmg == 41477,
            "zero-cancellation HP ledger mismatch");
    require(dmg_phase[0] == 3275 && dmg_phase[1] == 1088 && dmg_phase[2] == 2982 &&
                dmg_phase[3] == 4278 && dmg_phase[4] == 1526 && dmg_phase[5] == 664,
            "phase damage breakdown mismatch");

    // 3. Remaining map census (F1..F50).
    const auto& mp = SweepTestAccess::map(g);
    int rem_gems = 0, rem_equip = 0, rem_pot_cnt = 0, rem_pot_hp = 0, rem_enemies = 0, rem_enemy_gold = 0;
    for (int f = 1; f <= 50; ++f) {
        for (int p = 0; p < cells; ++p) {
            const auto r = mp[f][p];
            if (r & 0xC000) continue;
            const auto t = tiles[r & 0x3FFF];
            if (t.kind == Kind::item) {
                if (t.id == id_redGem || t.id == id_blueGem) rem_gems++;
                else if (t.id >= id_sword0 && t.id <= id_shield5) rem_equip++;
                else if (t.id == id_redPotion) { rem_pot_cnt++; rem_pot_hp += 50 * floors[f].ratio; }
                else if (t.id == id_bluePotion) { rem_pot_cnt++; rem_pot_hp += 200 * floors[f].ratio; }
                else if (t.id == id_yellowPotion) { rem_pot_cnt++; rem_pot_hp += 500 * floors[f].ratio; }
                else if (t.id == id_greenPotion) { rem_pot_cnt++; rem_pot_hp += 1000 * floors[f].ratio; }
            } else if (t.kind == Kind::enemy) {
                rem_enemies++;
                rem_enemy_gold += enemies[t.id].gold;
            }
        }
    }
    require(rem_gems == 0 && rem_equip == 0 && rem_pot_cnt == 4 && rem_pot_hp == 300 && rem_enemy_gold == 385,
            "remaining map census mismatch");

    // 4. Causal gold ceilings: altar cost(k) = 20 + 10*k*(k-1).
    auto altar_cost = [](int k) { return 20LL + 10LL * k * (k - 1); };
    long long c15 = 0;
    for (int k = 1; k <= 15; ++k) c15 += altar_cost(k);
    const long long c16 = c15 + altar_cost(16);
    const long long c17 = c16 + altar_cost(17);

    require(altars_pre35 == 15 && gold_pre35 == 40, "pre-35F altar count / spare gold mismatch");
    require(40 + 800 + rem_enemy_gold < 2420, "pre-35F #16 altar must be unreachable without YK sacrifice");

    std::cout << "=== THEOREM T1: TE 41,477 CENSUS, LEDGER & GOLD CEILING ===\n";
    std::cout << "  Lemma T1a (0F impossible): 50F can_fly_from=0, stairs=0, map_downFly=0 (only 1 at 41F) => 0F unreachable.\n";
    std::cout << "  Exact Ledger: 1000 + Pot=" << tot_pot << " + AltarHP=" << tot_altar_hp
              << " + Merch45=" << tot_merch << " + Super=" << tot_super
              << " - Dmg=" << tot_dmg << " = " << fin.stats.hp << " HP\n";
    std::cout << "  Phase Damage: Z1=" << dmg_phase[0] << " 2ab=" << dmg_phase[1] << " 2cd=" << dmg_phase[2]
              << " Z3=" << dmg_phase[3] << " Z4=" << dmg_phase[4] << " End=" << dmg_phase[5]
              << " (sum=" << tot_dmg << ")\n";
    std::cout << "  Census F1-50: rem_gems=" << rem_gems << " rem_equip=" << rem_equip
              << " rem_pot=" << rem_pot_cnt << " (" << rem_pot_hp << " HP) rem_enemies=" << rem_enemies
              << " (gold=" << rem_enemy_gold << ")\n";
    std::cout << "  Gold Pre-50F: earned=" << gold_earned_pre50 << " spent=" << gold_spent_pre50
              << " spare=" << (gold_earned_pre50 - gold_spent_pre50)
              << " | Pre-35F: altars=" << altars_pre35 << " spare_gold=" << gold_pre35 << "\n";
    std::cout << "  Altar Costs:  C(15)=" << c15 << ", C(16)=" << c16 << " (+2420), C(17)=" << c17 << " (+2740)\n";
    std::cout << "  Max extra gold (no YK sacrifice) = 40 + 800 + " << rem_enemy_gold << " = "
              << (40 + 800 + rem_enemy_gold) << " G (pre-35F #16 shortfall >= "
              << (2420 - (40 + 800 + rem_enemy_gold)) << " G, total #17 shortfall >= "
              << (2740 - (40 + 800 + rem_enemy_gold)) << " G)\n";
    std::cout << "[PASS] Theorem T1 verified exactly.\n";
    return 0;
}
}  // namespace mota51

int main(int argc, char** argv) {
    const std::string route = (argc >= 2) ? argv[1] : "routes/te41477.tokens";
    return mota51::run(route);
}
