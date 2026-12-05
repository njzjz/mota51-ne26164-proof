#include "mota51/game.hpp"

#include <algorithm>
#include <charconv>
#include <tuple>
#include <utility>

namespace mota51 {
namespace {

constexpr int size = 13;
constexpr int cells = size * size;
constexpr int near_any_stair = -2;
enum class Kind : std::uint8_t { empty, wall, door, stair, item, enemy, script };
enum Event : unsigned {
    interact = 1, after_battle = 2, after_door = 4, after_item = 8, before_battle = 16,
    forced_interact = 64, manual_battle = 128, first_arrive = 256, each_arrive = 512,
};
struct TileInfo {
    Kind kind{};
    int id{-1};  // Item, enemy, or the key required by a door.
};
using detail::Enemy;
struct FloorInfo {
    int ratio, upstairs, downstairs;
    bool hidden, can_fly_from, can_fly_to, first_arrive, each_arrive, auto_event, parallel_event;
    std::array<std::uint16_t, cells> tiles;
    std::array<std::int8_t, cells> stairs;
    std::array<std::uint8_t, cells> event;
};

#include "../data/tower.inc"

enum class Op : std::uint8_t {
    stop, test, jump, compare, assign, item_value, stat_value, enemy_value, choice, win, change_floor, forced_battle,
    set_tile, open_door, hide_tile, show_tile, move_tile, defeat, gauntlet, count_leftover, count_inventory, unimplemented,
};
struct Command { Op op; int first, second, third; };
struct Trigger { int floor, position; unsigned event; int entry; };
struct AutoTrigger { int floor, position; unsigned condition; int entry; };
#include "../data/events.inc"

constexpr std::uint16_t hidden = 0x8000;
constexpr std::uint16_t removed = 0x4000;
constexpr std::uint16_t tile_mask = 0x3FFF;
constexpr std::uint16_t visible_tile(std::uint16_t raw) { return (raw & hidden) ? 0 : (raw & tile_mask); }

constexpr std::array offsets{-size, 1, size, -1};
constexpr std::array<std::string_view, 4> directions{"up", "right", "down", "left"};
constexpr int at(int x_coord, int y_coord) { return x_coord + y_coord * size; }

constexpr bool interior(int position) {
    return position > size && position < cells - size && position % size > 0 && position % size < size - 1;
}

int integer(std::string_view text) {
    int value{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end ? value : -1;
}

struct Battle {
    std::int64_t damage{};
    bool fightable{};
    bool implemented{};
};

Battle battle(const Stats& stats, const Enemy& enemy, int enemy_id, bool cross, bool knife) {
    constexpr unsigned supported = (1U << 1) | (1U << 2) | (1U << 3) | (1U << 4) | (1U << 5) |
                                   (1U << 6) | (1U << 8) | (1U << 12) | (1U << 15) |
                                   (1U << 16) | (1U << 18);
    if (enemy.specials & ~supported) return {};
    auto attack = std::max<std::int64_t>(0, stats.attack);
    if ((cross && (enemy_id == id_zombie || enemy_id == id_zombieKnight || enemy_id == id_vampire)) ||
        (knife && enemy_id == id_magicDragon))
        attack *= 2;
    auto enemy_defense = static_cast<std::int64_t>(enemy.defense);
    if (enemy.has(3)) enemy_defense = std::max(enemy_defense, attack - 1);
    if (attack <= enemy_defense) return {0, false, true};

    const auto hit = attack - enemy_defense;
    const auto rounds = (enemy.hp + hit - 1) / hit;
    auto retaliation = enemy.has(2) ? static_cast<std::int64_t>(enemy.attack)
                                    : std::max<std::int64_t>(0, enemy.attack - stats.defense);
    if (enemy.has(4)) retaliation *= 2;
    if (enemy.has(5)) retaliation *= 3;
    if (enemy.has(6)) retaliation *= enemy.hits ? enemy.hits : 4;
    // The hero hits first and the enemy cannot retaliate after the killing hit.
    const auto enemy_rounds = rounds - (enemy.has(1) ? 0 : 1);
    const auto counters = enemy.has(8) ? rounds * (attack / 10) : 0;
    return {std::max<std::int64_t>(0, enemy_rounds * retaliation + counters - stats.shield), true, true};
}

}  // namespace

std::string_view detail::replay_item_name(std::string_view block) {
    if (block.starts_with('0') || block.starts_with('-')) return block;
    const int number = integer(block);
    if (number > 0 && number < static_cast<int>(tiles.size()) && tiles[number].kind == Kind::item)
        return item_names[tiles[number].id];
    return block;
}

Game::Game() : enemies_(enemies), stats_(initial_stats), floor_(hero_floor), position_(hero_pos) {
    static_assert(item_count <= std::tuple_size_v<decltype(items_)>);
    static_assert(script_flag_count <= std::tuple_size_v<decltype(script_flags_)>);
    static_assert(automatic_triggers.size() <= 64);
    for (std::size_t index = 0; index < floors.size(); ++index) map_[index] = floors[index].tiles;
    for (int position : wizard_traps) wizard_traps_.set(position);
    visited_ = std::uint64_t{1} << hero_floor;
    items_[id_fly] = 1;
    items_[id_I300] = 1;
    items_[id_I333] = 1;
}

Snapshot Game::snapshot() const noexcept {
    return {stats_, floor_, position_ % size, position_ / size, direction_,
            items_[id_yellowKey], items_[id_blueKey], items_[id_redKey]};
}

RouteTools Game::route_tools() const noexcept {
    return {items_[id_centerFly], items_[id_pickaxe], items_[id_bomb], items_[id_upFly],
            items_[id_downFly], items_[id_earthquake], items_[id_coin]};
}

std::string_view Game::ending() const noexcept {
    if (!won_) return {};
    if (script_flags_[sealed_ending_flag]) return no_damage_battle_ ? "TE-healing" : "TE";
    return no_damage_battle_ ? "NE-healing" : "NE";
}

StepResult Game::fail(StepResult result, std::string_view reason) noexcept {
    result_ = result;
    error_ = reason;
    return result;
}

Action decode_action(std::string_view token) {
    using Kind = Action::Kind;
    for (std::size_t index = 0; index < directions.size(); ++index) {
        if (token == directions[index]) return {Kind::walk, static_cast<int>(index)};
    }
    if (token == "turn") return {Kind::turn, 4};
    if (token == "help") return {Kind::help};
    if (token.starts_with("turn:")) {
        const auto direction = std::ranges::find(directions, token.substr(5));
        if (direction == directions.end()) return {};
        return {Kind::turn, static_cast<int>(direction - directions.begin())};
    }
    if (token.starts_with("move:")) {
        const auto point = token.substr(5);
        const auto separator = point.find(':');
        if (separator == std::string_view::npos) return {};
        const int target_x = integer(point.substr(0, separator));
        const int target_y = integer(point.substr(separator + 1));
        if (target_x < 1 || target_x > 11 || target_y < 1 || target_y > 11) return {};
        return {Kind::direct, at(target_x, target_y)};
    }
    if (token.starts_with("item:")) {
        const auto name = token.substr(5);
        const auto item = std::ranges::find(item_names, name);
        if (item == item_names.end()) return {};
        return {Kind::item, static_cast<int>(item - item_names.begin())};
    }
    if (token.starts_with("fly:MT")) return {Kind::fly, integer(token.substr(6))};
    if (token.starts_with("choices:")) return {Kind::choice, integer(token.substr(8))};
    return {Kind::unsupported};
}

StepResult Game::step(Action action) {
    using Kind = Action::Kind;
    if (result_ != StepResult::ok) return result_;
    if (won_) return fail(StepResult::illegal, "route contains actions after the ending");
    const int previous_walk = preceding_walk_;
    preceding_walk_ = action.kind == Kind::walk ? action.arg : -1;
    if (starting_choice_ < 2) {
        if (starting_choice_ == 0) {
            if (action.kind != Kind::choice || action.arg != 1)
                return fail(StepResult::illegal, "first choice must select pure mode");
            // Pure mode removes the four snowflake-related blocks in MT35.
            for (int pos : {at(5, 5), at(6, 5), at(7, 5), at(6, 6)}) map_[35][pos] = 0;
        } else {
            if (action.kind != Kind::choice || (action.arg != 0 && action.arg != 1))
                return fail(StepResult::illegal, "second choice must select a life mode");
            no_damage_battle_ = action.arg == 0;
        }
        ++starting_choice_;
        return StepResult::ok;
    }
    if (prompt_ != Prompt::none) {
        if (action.kind != Kind::choice) return fail(StepResult::illegal, "a prompt is waiting for a choice");
        return resolve_prompt(action.arg);
    }
    switch (action.kind) {
        case Kind::walk:
            if (action.arg < 0 || action.arg >= 4) break;
            return walk(static_cast<Direction>(action.arg));
        case Kind::turn:
            if (action.arg < 0 || action.arg > 4) break;
            direction_ = action.arg < 4 ? static_cast<Direction>(action.arg)
                                       : static_cast<Direction>((static_cast<unsigned>(direction_) + 1) % 4);
            return StepResult::ok;
        case Kind::direct:
            if (!interior(action.arg)) break;
            // A floor event can change facing after a walk was recorded. The
            // H5 direct-move routine uses the recorded direction instead.
            if (previous_walk >= 0) direction_ = static_cast<Direction>(previous_walk);
            return move_directly(action.arg);
        case Kind::item:
            if (action.arg < 0 || action.arg >= item_count) break;
            return use_item(action.arg);
        case Kind::help:
            prompt_ = Prompt::help;
            return StepResult::ok;
        case Kind::choice:
            return fail(StepResult::illegal, "no event is waiting for a choice");
        case Kind::invalid:
            break;
        case Kind::fly:
            if (action.arg < 0 || action.arg >= static_cast<int>(floors.size())) break;
            return fly_to(action.arg);
        case Kind::unsupported:
            return fail(StepResult::unsupported, "unimplemented route action");
    }
    return fail(StepResult::illegal, "malformed route action");
}

StepResult Game::walk(Direction direction) {
    direction_ = direction;
    const int next = position_ + offsets[static_cast<unsigned>(direction)];
    const auto& definition = floors[floor_];
    auto& current = map_[floor_];
    if (!interior(next)) return StepResult::ok;  // H5 records bumps, too.
    const auto tile = script_tile(next);
    const auto [kind, id] = tiles[tile];
    const auto event = definition.event[next];
    const int stairs = definition.stairs[next];
    const bool has_builtin_trigger = kind == Kind::door || kind == Kind::enemy || kind == Kind::item ||
                                     (kind == Kind::stair && stairs != 0);
    const bool active_event = (event & Event::interact) && ((event & forced_interact) || !has_builtin_trigger) &&
                              !(current[next] & (hidden | removed)) &&
                              !(floor_ == 3 && next == at(5, 9) && prison_reset_) &&
                              !(floor_ == 2 && ((next == at(3, 7) && escaped_cell_) || (next == at(11, 7) && blessed_)));
    if (kind == Kind::script || active_event || (floor_ == 2 && next == at(1, 9) && tile == 123))
        return interact(next);

    if (kind == Kind::wall) return StepResult::ok;
    if (kind == Kind::door) {
        if (id >= 0 && items_[id] == 0) return StepResult::ok;
        if (id >= 0) --items_[id];
        current[next] = removed;
        if (event & after_door) {
            const auto result = run_trigger(next, after_door);
            if (result != StepResult::ok) return result;
        }
        return check_automatic();
    }

    if (definition.parallel_event)
        return fail(StepResult::unsupported, "movement requires unimplemented floor or terrain rules");
    const auto move_damage = terrain_damage(floor_, next);
    if (move_damage >= stats_.hp) return StepResult::ok;
    Battle encounter{};
    if (kind == Kind::enemy) {
        if (event & before_battle)
            return fail(StepResult::unsupported, "fight requires a scripted event");
        encounter = battle(stats_, enemies_[id], id, items_[id_cross] > 0, items_[id_knife] > 0);
        if (!encounter.implemented) return fail(StepResult::unsupported, "enemy uses an unimplemented battle rule");
        if (!encounter.fightable || encounter.damage + move_damage >= stats_.hp) return StepResult::ok;
    }
    const int previous_position = position_;
    position_ = next;
    if (script_tile(previous_position) == 168) current[previous_position] = 1;
    if (poisoned_) {
        stats_.hp -= 10;
        if (stats_.hp <= 0) return fail(StepResult::illegal, "poison killed the hero");
    }
    stats_.hp -= move_damage;
    if (stats_.hp <= 0) return fail(StepResult::illegal, "terrain damage killed the hero");
    move_repulsing_enemies(next);

    if (kind == Kind::enemy) {
        if (encounter.damage >= stats_.hp) return fail(StepResult::illegal, "battle is lethal after terrain damage");
        stats_.hp += no_damage_battle_ ? encounter.damage : -encounter.damage;
        stats_.gold += enemies_[id].gold * (items_[id_coin] > 0 ? 2 : 1);
        poisoned_ |= enemies_[id].has(12);
        current[next] = 0;
        if (event & after_battle) {
            const auto result = run_trigger(next, after_battle);
            if (result != StepResult::ok) return result;
        }
    } else if (kind == Kind::item) {
        if (const auto collected = collect(id); collected != StepResult::ok) return collected;
        current[next] &= removed;
        if ((event & after_item) && !(floor_ == 1 && next == at(2, 11) && id == id_fly)) {
            const auto result = run_trigger(next, after_item);
            if (result != StepResult::ok) return result;
        }
    } else if (kind == Kind::stair && stairs) {
        int target = floor_ + stairs;
        while (target >= 0 && target < static_cast<int>(floors.size()) && floors[target].hidden) target += stairs;
        if (target < 0 || target >= static_cast<int>(floors.size()))
            return fail(StepResult::unsupported, "stair does not lead to a supported floor");
        return enter_floor(target, stairs == 1 ? floors[target].downstairs : floors[target].upstairs);
    }
    if (floor_ == 47) trigger_wizard_trap(next);
    // The movement hook runs before a scripted battle/pickup finishes (seeing
    // the action lock) and before floor autoEvents open doors or spawn rewards.
    // Run auto_clear() before check_automatic() so newly revealed tiles wait
    // until a subsequent move, matching H5 replay timing.
    if (!((kind == Kind::enemy && (event & after_battle)) || (kind == Kind::item && (event & after_item)))) {
        if (const auto result = auto_clear(); result != StepResult::ok) return result;
    }
    return check_automatic();
}

StepResult Game::interact(int target) {
    // MT3's cutscene sets up an ambush only for the animation, then removes
    // those six cells and transports the hero. None of its intermediate
    // scenery can be visited as part of a replay action.
    if (floor_ == 3 && target == at(5, 9) && !prison_reset_) {
        for (int pos : {at(5, 7), at(5, 8), at(4, 9), at(6, 9), at(5, 10), at(5, 9)}) map_[3][pos] = 0;
        stats_.hp = 400;
        stats_.attack = 10;
        stats_.defense = 10;
        magic_immunity_ = false;
        prison_reset_ = true;
        direction_ = Direction::down;
        return enter_floor(2, at(3, 8));
    }
    if (floor_ == 2 && target == at(3, 7) && !escaped_cell_) {
        map_[2][at(2, 7)] = 0;
        map_[2][at(3, 7)] = 0;
        map_[2][at(1, 9)] = 123;
        escaped_cell_ = true;
        return StepResult::ok;
    }
    if (floor_ == 2 && target == at(1, 9) && map_[2][target] == 123 && escaped_cell_) {
        map_[2][target] = removed;
        return StepResult::ok;
    }
    if (floor_ == 2 && target == at(11, 7) && !blessed_) {
        prompt_ = Prompt::bless;
        prompt_pos_ = target;
        return StepResult::ok;
    }
    const auto tile = script_tile(target);
    if (tile == 168 && (floor_ == 33 || floor_ == 38)) {
        const Direction allowed = floor_ == 33 ? Direction::right : Direction::down;
        if (direction_ == allowed) position_ = target;
        else map_[floor_][target] = 1;
        return check_automatic();
    }
    for (const auto& event : script_triggers) {
        if (event.floor != floor_ || event.position != target || event.event != Event::interact) continue;
        if (tile == 0 || tiles[tile].kind == Kind::stair) {
            const auto damage = terrain_damage(floor_, target);
            if (damage >= stats_.hp) return StepResult::ok;
            if (poisoned_) stats_.hp -= 10;
            stats_.hp -= damage;
            if (stats_.hp <= 0) return fail(StepResult::illegal, "the hero died entering an event tile");
            position_ = target;
        }
        const auto result = run_script(event.entry, target);
        return result == StepResult::ok ? check_automatic() : result;
    }
    if (tile == 121) {
        if (floor_ == 2 || floor_ == 3) {
            prompt_ = Prompt::elder;
            prompt_pos_ = target;
        } else {
            map_[floor_][target] = removed;
        }
        return StepResult::ok;
    }
    if (tile == 122) {
        if ((merchant_sold_ >> floor_) & 1U) map_[floor_][target] = removed;
        else {
            prompt_ = Prompt::merchant;
            prompt_pos_ = target;
        }
        return StepResult::ok;
    }
    if (tile == 131 && (floor_ == 4 || floor_ == 12 || floor_ == 32 || floor_ == 46)) {
        prompt_ = Prompt::altar;
        prompt_pos_ = target;
        return StepResult::ok;
    }
    return fail(StepResult::unsupported, "tile interaction requires a tower script");
}

StepResult Game::resolve_prompt(int choice) {
    const auto type = prompt_;
    prompt_ = Prompt::none;
    if (type == Prompt::help) {
        if (choice == 4) prompt_ = Prompt::auto_settings;
        else if (choice != 6) return fail(StepResult::unsupported, "unimplemented help menu entry");
        return StepResult::ok;
    }
    if (type == Prompt::auto_settings) {
        prompt_ = Prompt::auto_settings;
        switch (choice) {
            case 0: auto_battle_ = !auto_battle_; break;
            case 1: auto_item_ = auto_item_ == AutoItem::off ? AutoItem::all : AutoItem::off; break;
            case 2: auto_wall_ = !auto_wall_; break;
            case 3: prompt_ = Prompt::help; break;
            case 4:
                if (auto_item_ == AutoItem::off) return fail(StepResult::illegal, "auto pickup is disabled");
                auto_item_ = auto_item_ == AutoItem::all ? AutoItem::no_potions : AutoItem::all;
                break;
            default: return fail(StepResult::illegal, "unknown auto setting");
        }
        return StepResult::ok;
    }
    if (type == Prompt::script && choice >= 0 && choice < choice_count_) {
        const auto result = run_script(script_choices[choice_base_ + choice], prompt_pos_);
        return result == StepResult::ok ? check_automatic() : result;
    }
    if (type == Prompt::elder && choice == 0) {
        if (floor_ == 3) ++items_[id_book];
        else stats_.gold += 1000;
        map_[floor_][prompt_pos_] = removed;
        return StepResult::ok;
    }
    if (type == Prompt::bless && (choice == 0 || choice == 1)) {
        if (choice == 0) {
            stats_.attack += (3 * stats_.attack + 50) / 100;
            stats_.defense += (3 * stats_.defense + 50) / 100;
            map_[floor_][prompt_pos_] = removed;
            blessed_ = true;
        }
        return StepResult::ok;
    }
    if (type == Prompt::merchant && (choice == 0 || choice == 1)) {
        if (choice == 1) return StepResult::ok;
        struct Offer { int floor, cost, hp; std::int16_t yellow, blue, red, earthquake; };
        // Each merchant has one offer, then becomes a one-time conversation.
        constexpr std::array offers{
            Offer{6, 50, 0, 0, 1, 0, 0}, Offer{7, 50, 0, 5, 0, 0, 0}, Offer{12, 800, 0, 0, 0, 1, 0},
            Offer{15, 200, 0, 0, 1, 0, 0}, Offer{31, 1000, 0, 4, 1, 0, 0}, Offer{38, 200, 0, 3, 0, 0, 0},
            Offer{39, 2000, 0, 0, 3, 0, 0}, Offer{45, 1000, 2000, 0, 0, 0, 0}, Offer{47, 4000, 0, 0, 0, 0, 1},
        };
        for (const auto& offer : offers) {
            if (offer.floor != floor_) continue;
            if (stats_.gold < offer.cost) return StepResult::ok;
            stats_.gold -= offer.cost;
            stats_.hp += offer.hp;
            items_[id_yellowKey] = static_cast<std::int16_t>(items_[id_yellowKey] + offer.yellow);
            items_[id_blueKey] = static_cast<std::int16_t>(items_[id_blueKey] + offer.blue);
            items_[id_redKey] = static_cast<std::int16_t>(items_[id_redKey] + offer.red);
            items_[id_earthquake] = static_cast<std::int16_t>(items_[id_earthquake] + offer.earthquake);
            merchant_sold_ |= std::uint64_t{1} << floor_;
            return StepResult::ok;
        }
        return fail(StepResult::unsupported, "unknown merchant offer");
    }
    if (type == Prompt::altar && choice >= 0 && choice <= 3) {
        if (choice == 3) return StepResult::ok;
        const auto cost = 20 + 10 * static_cast<std::int64_t>(altar_buys_) * (altar_buys_ + 1);
        if (stats_.gold >= cost) {
            stats_.gold -= cost;
            if (choice == 0) stats_.hp += 100 * (altar_buys_ + 1);
            if (choice == 1) stats_.attack += 2 * floors[floor_].ratio;
            if (choice == 2) stats_.defense += 4 * floors[floor_].ratio;
            ++altar_buys_;
        }
        prompt_ = Prompt::altar;
        return StepResult::ok;
    }
    return fail(StepResult::illegal, "choice index is not available in this prompt");
}

std::uint16_t Game::script_tile(int position) const {
    return visible_tile(map_[floor_][position]);
}

std::int64_t Game::script_value(unsigned expression) const {
    switch (expression) {
#include "../data/event-expressions.inc"
        default: return 0;  // Expression indices are generated, not route input.
    }
}

StepResult Game::run_script(int entry, int event_position) {
    const auto assign = [](auto& target, std::int64_t value, int operation) {
        using Target = std::remove_reference_t<decltype(target)>;
        const auto current = static_cast<std::int64_t>(target);
        std::int64_t updated = value;
        if (operation == 1) updated = current + value;
        else if (operation == 2) updated = current - value;
        else if (operation == 3) updated = value != 0 ? current / value : current;
        target = static_cast<Target>(updated);
    };
    // A verified route may be untrusted. Bound internal execution between
    // actions so an accidental cycle in a compiled event cannot hang replay.
    for (int index = entry, instruction = 0; instruction < 10'000; ++instruction) {
        const auto [op, first, second, third] = script_code[index++];
        switch (op) {
            case Op::stop: return StepResult::ok;
            case Op::test: if (!script_value(first)) index = second; break;
            case Op::jump: index = first; break;
            case Op::compare: if (script_value(first) != script_value(second)) index = third; break;
            case Op::assign: assign(script_flags_[first], script_value(second), third); break;
            case Op::item_value: assign(items_[first], script_value(second), third); break;
            case Op::stat_value: {
                constexpr std::array fields{&Stats::hp, &Stats::attack, &Stats::defense, &Stats::gold, &Stats::shield};
                assign(stats_.*fields[first], script_value(second), third);
                break;
            }
            case Op::enemy_value: {
                auto& enemy = enemies_[first];
                constexpr std::array fields{&Enemy::hp, &Enemy::attack, &Enemy::defense};
                const auto value = script_value(third);
                if (second % 4 == 3) enemy.specials = value ? 1U << value : 0;
                else assign(enemy.*fields[second % 4], value, second / 4);
                break;
            }
            case Op::choice:
                prompt_ = Prompt::script;
                prompt_pos_ = event_position;
                choice_base_ = first;
                choice_count_ = second;
                return StepResult::ok;
            case Op::win:
                won_ = true;
                return StepResult::ok;
            case Op::change_floor: {
                if (third >= 0) direction_ = static_cast<Direction>(third);
                int floor = first;
                if (floor < 0) {
                    floor = floor_ + 1;
                    while (floor < static_cast<int>(floors.size()) && floors[floor].hidden) ++floor;
                }
                if (floor < 0 || floor >= static_cast<int>(floors.size()))
                    return fail(StepResult::unsupported, "scripted transfer outside the tower");
                const auto result = enter_floor(floor, second < 0 ? floors[floor].downstairs : second);
                if (result != StepResult::ok) return result;
                break;
            }
            case Op::forced_battle: {
                const auto result = forced_battle(first);
                if (result != StepResult::ok) return result;
                break;
            }
            case Op::defeat:
                return fail(StepResult::illegal, "the hero died in a scripted battle");
            case Op::gauntlet: {
                constexpr std::array wave{at(5, 4), at(4, 4), at(3, 4), at(7, 4), at(8, 4), at(9, 4),
                    at(4, 2), at(3, 2), at(2, 2), at(8, 2), at(9, 2), at(10, 2), at(6, 1)};
                for (int source : wave) {
                    const auto tile = script_tile(source);
                    if (!tile) continue;
                    const auto [kind, id] = tiles[tile];
                    if (kind != Kind::enemy) return fail(StepResult::unsupported, "gauntlet formation contains a non-enemy");
                    map_[floor_][source] = removed;
                    if (const auto result = forced_battle(id); result != StepResult::ok) return result;
                }
                map_[floor_][at(6, 1)] = 87;
                break;
            }
            case Op::count_leftover: {
                std::int64_t remaining = 0;
                for (const auto& floor : map_) {
                    for (const auto raw : floor) remaining += tiles[visible_tile(raw)].kind == Kind::enemy;
                }
                script_flags_[first] = remaining;
                break;
            }
            case Op::count_inventory: {
                std::int64_t quantity = 0;
                for (int item = 0; item < item_count; ++item) {
                    if (item != id_yellowKey && item != id_blueKey && item != id_redKey) quantity += items_[item];
                }
                stats_.hp = quantity - 1;
                break;
            }
            case Op::set_tile: case Op::open_door: case Op::hide_tile: case Op::show_tile: {
                const int position = first < 0 ? event_position : first;
                const int floor = second < 0 ? floor_ : second;
                auto& cell = map_[floor][position];
                if (op == Op::set_tile) cell = static_cast<std::uint16_t>(third) | (cell & removed);
                if (op == Op::open_door) {
                    if (third) {
                        const auto [kind, id] = tiles[visible_tile(cell)];
                        if (kind != Kind::door || (id >= 0 && !items_[id]))
                            return fail(StepResult::illegal, "scripted door lacks the required key");
                        if (id >= 0) --items_[id];
                    }
                    cell = 0;
                }
                if (op == Op::hide_tile) cell = third ? removed : static_cast<std::uint16_t>(cell | hidden);
                if (op == Op::show_tile) {
                    cell &= static_cast<std::uint16_t>(~(removed | hidden));
                    if (cell == 0 && floors[floor].stairs[position])
                        cell = floors[floor].stairs[position] > 0 ? 87 : 88;
                }
                break;
            }
            case Op::move_tile: {
                const int source = first < 0 ? event_position : first;
                const auto tile = script_tile(source);
                map_[floor_][source] = removed;
                if (third) {
                    const int target = source + second;
                    if (target < 0 || target >= cells)
                        return fail(StepResult::unsupported, "scripted block destination outside map");
                    map_[floor_][target] = tile;
                }
                break;
            }
            case Op::unimplemented: return fail(StepResult::unsupported, "tower event contains an unimplemented opcode");
        }
    }
    return fail(StepResult::unsupported, "script exceeded the instruction limit");
}

StepResult Game::run_trigger(int position, unsigned trigger) {
    for (const auto& event : script_triggers) {
        if (event.floor == floor_ && event.position == position && event.event == trigger)
            return run_script(event.entry, position);
    }
    return fail(StepResult::unsupported, "missing compiled trigger");
}

StepResult Game::check_automatic() {
    if (!floors[floor_].auto_event || prompt_ != Prompt::none || won_) return StepResult::ok;
    for (unsigned index = 0; index < automatic_triggers.size(); ++index) {
        const auto& event = automatic_triggers[index];
        const auto mark = std::uint64_t{1} << index;
        if (event.floor == floor_ && !(auto_done_ & mark) && script_value(event.condition)) {
            auto_done_ |= mark;
            if (const auto result = run_script(event.entry, event.position); result != StepResult::ok) return result;
        }
    }
    return StepResult::ok;
}

bool Game::blocks_auto_clear(int position) const {
    if (terrain_damage(floor_, position) != 0 || (floor_ == 47 && wizard_traps_.test(position))) return true;
    // Blocking ranged damage with the shield does not prevent repulsion.
    for (int offset : offsets) {
        const auto [kind, id] = tiles[script_tile(position + offset)];
        const int destination = position + 2 * offset;
        if (kind == Kind::enemy && enemies_[id].has(18) && interior(destination) && !script_tile(destination))
            return true;
    }
    return false;
}

StepResult Game::auto_clear() {
    if ((!auto_battle_ && !auto_wall_ && auto_item_ == AutoItem::off) || prompt_ != Prompt::none || won_)
        return StepResult::ok;
    const auto& info = floors[floor_];
    const auto origin = script_tile(position_);
    // The game checks the original event table at the hero's cell, not just
    // the current blocks. A removed cutscene can still suppress this sweep.
    if (info.parallel_event || (info.event[position_] & Event::interact) ||
        (origin && tiles[origin].kind != Kind::item) || blocks_auto_clear(position_)) return StepResult::ok;

    // Order matters: an item can change which enemies are free to fight at
    // later cells. Match the engine's up, left, down, right discovery order.
    constexpr std::array scan{-size, -1, size, 1};
    std::bitset<cells> seen;
    std::array<int, cells> queue;
    int head = 0, tail = 0;
    queue[tail++] = position_;
    seen.set(position_);
    while (head < tail) {
        const int current = queue[head++];
        for (int offset : scan) {
            const int next = current + offset;
            if (!interior(next) || seen.test(next)) continue;
            seen.set(next);
            // The floor script moves and clears foreground trap markers.
            if (floor_ == 47 && wizard_traps_.test(next)) continue;
            auto& cell = map_[floor_][next];
            const auto tile = visible_tile(cell);
            const auto [kind, id] = tiles[tile];
            const auto event = info.event[next];
            if ((event & Event::interact) && !(cell & (hidden | removed))) continue;
            if (kind == Kind::enemy && auto_battle_ && !(event & (manual_battle | Event::interact)) &&
                !enemies_[id].has(12)) {
                const auto encounter = battle(stats_, enemies_[id], id, items_[id_cross] > 0, items_[id_knife] > 0);
                if (!encounter.implemented || !encounter.fightable || encounter.damage != 0) continue;
                stats_.gold += enemies_[id].gold * (items_[id_coin] > 0 ? 2 : 1);
                cell &= removed;
            } else if (kind == Kind::item && auto_item_ != AutoItem::off) {
                if (blocks_auto_clear(next) || (auto_item_ == AutoItem::no_potions &&
                    ((id >= id_redPotion && id <= id_greenPotion) || id == id_superPotion))) continue;
                if (const auto result = collect(id); result != StepResult::ok) return result;
                cell &= removed;
                if ((event & after_item) && id != id_fly)
                    return fail(StepResult::unsupported, "auto pickup has a scripted effect");
            } else if (auto_wall_ && (tile == 2 || (tile == 5 && items_[id_snow]))) {
                cell = 0;
            } else if (tile) {
                continue;
            }
            if (!blocks_auto_clear(next)) queue[tail++] = next;
        }
    }
    return check_automatic();
}

bool Game::can_battle(int enemy) const {
    const auto result = battle(stats_, enemies_[enemy], enemy, items_[id_cross] > 0, items_[id_knife] > 0);
    return result.implemented && result.fightable && result.damage < stats_.hp;
}

StepResult Game::forced_battle(int enemy) {
    const auto result = battle(stats_, enemies_[enemy], enemy, items_[id_cross] > 0, items_[id_knife] > 0);
    if (!result.implemented) return fail(StepResult::unsupported, "forced fight uses an unsupported special");
    if (!result.fightable || result.damage >= stats_.hp) return fail(StepResult::illegal, "a forced fight killed the hero");
    stats_.hp += no_damage_battle_ ? result.damage : -result.damage;
    stats_.gold += enemies_[enemy].gold * (items_[id_coin] > 0 ? 2 : 1);
    poisoned_ |= enemies_[enemy].has(12);
    return StepResult::ok;
}

int Game::count_tiles(int floor, std::uint16_t tile) const {
    return static_cast<int>(std::ranges::count_if(map_[floor], [tile](auto raw) { return visible_tile(raw) == tile; }));
}

std::int64_t Game::terrain_damage(int floor, int position) const {
    if (magic_immunity_) return 0;
    const auto& map = map_[floor];
    std::int64_t damage = 0;
    for (int offset : offsets) {
        const int neighbor = position + offset;
        const auto [kind, id] = tiles[visible_tile(map[neighbor])];
        if (kind != Kind::enemy) continue;
        const auto& enemy = enemies_[id];
        // Both tower wizards with zone damage use a radius-one cross.
        if (enemy.has(15) || enemy.has(18)) damage += enemy.value;
    }
    for (int offset : {1, size}) {
        const auto tile = visible_tile(map[position - offset]);
        const auto [kind, id] = tiles[tile];
        if (kind == Kind::enemy && visible_tile(map[position + offset]) == tile && enemies_[id].has(16))
            return damage + std::max<std::int64_t>(0, stats_.hp - damage) / 2;
    }
    return damage;
}

void Game::move_repulsing_enemies(int position) {
    // Repulsion moves the adjacent enemy away from the hero, even when the
    // sacred shield has suppressed the incoming magic damage.
    for (int offset : offsets) {
        const int source = position + offset;
        const int target = position + 2 * offset;
        const auto tile = script_tile(source);
        const auto [kind, id] = tiles[tile];
        if (kind != Kind::enemy || !enemies_[id].has(18) || !interior(target) || script_tile(target)) continue;
        if ((floors[floor_].event[target] & Event::interact) && !(map_[floor_][target] & (hidden | removed))) continue;
        map_[floor_][source] = removed;
        map_[floor_][target] = tile;
    }
}

void Game::trigger_wizard_trap(int position) {
    if (!wizard_traps_.test(position)) return;
    wizard_traps_.reset(position);
    for (int offset : offsets) {
        const int source = position + offset;
        const int target = position + 2 * offset;
        if (!interior(source) || !interior(target) || script_tile(source) != 220) continue;
        auto& floor = map_[47];
        if (visible_tile(floor[target]) == 0 && !(floor[target] & hidden) &&
            (!(floors[47].event[target] & Event::interact) || (floor[target] & removed))) {
            floor[source] = removed;
            floor[target] = 220;
            if (wizard_traps_.test(target)) {
                const int beyond = target + offset;
                if (beyond >= 0 && beyond < cells && !(floors[47].event[beyond] & Event::interact)) wizard_traps_.set(beyond);
                wizard_traps_.set(source);
            }
        }
        wizard_traps_.reset(target);
    }
}

StepResult Game::collect(int item) {
    const int ratio = floors[floor_].ratio;
    switch (item) {
        case id_redGem: stats_.attack += ratio; break;
        case id_blueGem: stats_.defense += ratio; break;
        case id_greenGem: stats_.shield += 5 * ratio; break;
        case id_redPotion: stats_.hp += 50 * ratio; break;
        case id_bluePotion: stats_.hp += 200 * ratio; break;
        case id_yellowPotion: stats_.hp += 500 * ratio; break;
        case id_greenPotion: stats_.hp += 800 * ratio; break;
        case id_sword1: stats_.attack += 10; break;
        case id_sword2: stats_.attack += 20; break;
        case id_sword3: stats_.attack += 40; break;
        case id_sword4: stats_.attack += 50; break;
        case id_sword5: stats_.attack += 100; break;
        case id_shield1: stats_.defense += 10; break;
        case id_shield2: stats_.defense += 20; break;
        case id_shield3: stats_.defense += 40; break;
        case id_shield4: stats_.defense += 50; break;
        case id_shield5: stats_.defense += 100; magic_immunity_ = true; break;
        case id_fly: full_fly_ = true; items_[item] = 1; break;
        case id_centerFly3: items_[id_centerFly] += 3; break;
        case id_yellowKey: case id_blueKey: case id_redKey:
        case id_superPotion: case id_book: case id_coin: case id_snow: case id_cross:
        case id_knife: case id_amulet: case id_greenKey: case id_steelKey: case id_pickaxe:
        case id_bomb: case id_centerFly: case id_upFly: case id_downFly: case id_earthquake: case id_bigKey:
        case id_poisonWine: case id_wand: ++items_[item]; break;
        default: return fail(StepResult::unsupported, "unimplemented pickup effect");
    }
    return StepResult::ok;
}

StepResult Game::enter_floor(int floor, int position) {
    const auto& info = floors[floor];
    const auto visit = std::uint64_t{1} << floor;
    if (!interior(position)) return fail(StepResult::unsupported, "unhandled arrival location");
    const bool first = !(visited_ & visit);
    visited_ |= visit;
    floor_ = floor;
    position_ = position;
    if (first && info.first_arrive) {
        const auto result = run_trigger(-1, first_arrive);
        if (result != StepResult::ok) return result;
    }
    if (info.each_arrive) {
        const auto result = run_trigger(-1, each_arrive);
        if (result != StepResult::ok) return result;
    }
    return check_automatic();
}

int Game::walk_distance(int floor, int from, int target) const {
    if (!interior(from) || (target != near_any_stair && !interior(target))) return -1;
    const auto& definition = floors[floor];
    const auto& map = map_[floor];
    const auto reached = [&](int position) {
        if (target != near_any_stair) return position == target;
        const auto is_stair = [&](int coordinate) { return tiles[visible_tile(map[coordinate])].kind == Kind::stair; };
        if (is_stair(position)) return true;
        for (int offset : offsets) {
            if (is_stair(position + offset)) return true;
        }
        return false;
    };
    if (reached(from)) return 0;
    const auto start_tile = visible_tile(map[from]);
    if ((start_tile && tiles[start_tile].kind != Kind::stair) || terrain_damage(floor, from) > 0) return -1;
    std::array<std::int8_t, cells> distance;
    distance.fill(-1);
    std::array<std::uint8_t, cells> queue;
    int front = 0, back = 0;
    queue[back++] = static_cast<std::uint8_t>(from);
    distance[from] = 0;
    while (front < back) {
        const int current = queue[front++];
        for (int offset : offsets) {
            const int next = current + offset;
            if (distance[next] >= 0 || visible_tile(map[next]) || !interior(next)) continue;
            if ((definition.event[next] & Event::interact) && !(map[next] & (hidden | removed)) &&
                !(floor == 3 && prison_reset_ && next == at(5, 9)) &&
                !(floor == 2 && escaped_cell_ && next == at(3, 7)) &&
                !(floor == 2 && blessed_ && next == at(11, 7))) continue;
            if ((floor == 47 && wizard_traps_.test(next)) || terrain_damage(floor, next) != 0) continue;
            if (reached(next)) return distance[current] + 1;
            distance[next] = static_cast<std::int8_t>(distance[current] + 1);
            queue[back++] = static_cast<std::uint8_t>(next);
        }
    }
    return -1;
}

StepResult Game::move_directly(int position) {
    const auto& info = floors[floor_];
    if (info.parallel_event)
        return fail(StepResult::unsupported, "direct moves in this part of the tower require additional rules");
    const int distance = walk_distance(floor_, position_, position);
    if (distance < 0) return fail(StepResult::illegal, "direct move is not connected by empty walkable cells");
    if (poisoned_) {
        const int damage = 10 * distance;
        if (damage >= stats_.hp) return fail(StepResult::illegal, "direct move would be lethal");
        stats_.hp -= damage;
    }
    position_ = position;
    return auto_clear();
}

StepResult Game::fly_to(int floor) {
    if (!items_[id_fly] || !floors[floor_].can_fly_from || !floors[floor].can_fly_to || !(visited_ & (std::uint64_t{1} << floor)))
        return fail(StepResult::illegal, "floor transfer is not available");
    if (!full_fly_) {
        // Match the starter wand's recursion from destination back to source.
        // Reaching a hidden floor terminates that recursion successfully.
        if (floor == floor_) {
            if (walk_distance(floor_, position_, floors[floor].downstairs) < 0)
                return fail(StepResult::illegal, "starter wand cannot reach the downstairs landing");
        } else {
            const int step = floor > floor_ ? 1 : -1;
            int intermediate = floor - step;
            for (; intermediate != floor_; intermediate -= step) {
                const auto& candidate = floors[intermediate];
                if (candidate.hidden) break;
                const int from = step == 1 ? candidate.upstairs : candidate.downstairs;
                const int to = step == 1 ? candidate.downstairs : candidate.upstairs;
                if (walk_distance(intermediate, from, to) < 0)
                    return fail(StepResult::illegal, "an intermediate floor blocks the starter wand");
            }
            if (intermediate == floor_ && floor_ != 0 && floor_ != 44) {
                const int start = step == 1 ? floors[floor_].upstairs : floors[floor_].downstairs;
                if (walk_distance(floor_, position_, start) < 0)
                    return fail(StepResult::illegal, "starter wand cannot reach a landing in that direction");
            }
        }
    }
    // One flood fill finds any reachable stair frontage, not one BFS per stair.
    if (walk_distance(floor_, position_, near_any_stair) < 0)
        return fail(StepResult::illegal, "wand cannot reach any stair");
    const auto& target = floors[floor];
    return enter_floor(floor, floor_ <= floor ? target.downstairs : target.upstairs);
}

StepResult Game::use_item(int item) {
    if (items_[item] <= 0) return fail(StepResult::illegal, "item not in inventory");
    if (item == id_upFly || item == id_downFly) {
        const int target = floor_ + (item == id_upFly ? 1 : -1);
        if (target < 0 || (item == id_upFly && floor_ >= 49) || visible_tile(map_[target][position_]) != 0)
            return fail(StepResult::illegal, "blocked same-coordinate floor transfer");
        --items_[item];
        return enter_floor(target, position_);
    }
    if (item == id_superPotion) {
        --items_[item];
        stats_.hp += ((74 * (stats_.attack + stats_.defense) + 50) / 100) * 10;
        return StepResult::ok;
    }
    if (item == id_centerFly) {
        const int target = cells - 1 - position_;
        const auto tile = script_tile(target);
        if (tile && tile != 17) return fail(StepResult::illegal, "mirrored cell is occupied");
        --items_[item];
        position_ = target;
        if (floor_ == 47) trigger_wizard_trap(position_);
        return check_automatic();
    }
    if (item == id_snow || item == id_pickaxe || item == id_earthquake || item == id_bigKey) {
        const auto can_clear = [item](std::uint16_t tile) {
            if (item == id_snow) return tile == 5;
            if (item == id_bigKey) return tile == 81;
            return tile == 1 || tile == 2;
        };
        bool used = false;
        for (int position = 0; position < cells; ++position) {
            // Never alter the outer boundary walls (x/y in {0, 12}).
            if (!interior(position)) continue;
            if (item == id_snow || item == id_pickaxe) {
                const auto distance = std::abs(position % size - position_ % size) +
                                      std::abs(position / size - position_ / size);
                if (distance != 1) continue;
            }
            if (!can_clear(script_tile(position))) continue;
            if (floors[floor_].event[position] & after_door)
                return fail(StepResult::unsupported, "tool opened a scripted door");
            map_[floor_][position] &= removed;
            used = true;
        }
        if (!used) return fail(StepResult::illegal, "tool has no valid target");
        if (item != id_snow) --items_[item];
        return check_automatic();
    }
    if (item == id_bomb) {
        std::array<int, 4> scripted{};
        int count = 0;
        bool used = false;
        for (int offset : offsets) {
            const auto target = position_ + offset;
            if (!interior(target)) continue;
            const auto [kind, id] = tiles[script_tile(target)];
            if (kind != Kind::enemy || enemies_[id].hp >= 500) continue;
            stats_.gold += enemies_[id].gold;  // The bomb reward is not doubled by the coin.
            map_[floor_][target] &= removed;
            used = true;
            if (floors[floor_].event[target] & after_battle) scripted[count++] = target;
        }
        if (!used) return fail(StepResult::illegal, "bomb has no valid target");
        --items_[item];
        for (int index = 0; index < count; ++index) {
            if (const auto result = run_trigger(scripted[index], after_battle); result != StepResult::ok) return result;
        }
        return check_automatic();
    }
    if (item == id_poisonWine) {
        if (!poisoned_) return fail(StepResult::illegal, "hero is not poisoned");
        --items_[item];
        poisoned_ = false;
        return StepResult::ok;
    }
    return fail(StepResult::unsupported, "unimplemented item use");
}

}  // namespace mota51
