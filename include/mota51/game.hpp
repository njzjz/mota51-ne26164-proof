#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mota51 {

enum class Direction : std::uint8_t { up, right, down, left };

struct Stats {
    std::int64_t hp{}, attack{}, defense{}, shield{}, gold{};

    bool operator==(const Stats&) const = default;
};

namespace detail {
/// Translate a numeric block in the original compact replay's item grammar.
[[nodiscard]] std::string_view replay_item_name(std::string_view block);

struct Enemy {
    int hp, attack, defense, gold;
    unsigned specials;
    int value, hits;

    [[nodiscard]] constexpr bool has(unsigned special) const { return (specials >> special) & 1U; }
};
}  // namespace detail

struct Snapshot {
    Stats stats;
    int floor{}, x{}, y{};
    Direction direction{};
    int yellow_keys{}, blue_keys{}, red_keys{};

    bool operator==(const Snapshot&) const = default;
};

/// Consumable routing tools and the lucky coin, separate from the score snapshot.
struct RouteTools {
    int mirrors{}, pickaxes{}, bombs{}, up_wings{}, down_wings{}, earthquakes{}, coins{};
};

enum class StepResult : std::uint8_t { ok, illegal, unsupported };

/// Untrusted route command decoded once before repeatedly checking candidates.
/// Arguments are internally validated again before indexing any state table.
struct Action {
    enum class Kind : std::uint8_t { walk, turn, direct, item, fly, choice, help, invalid, unsupported };
    Kind kind{Kind::invalid};
    int arg{};
};

[[nodiscard]] Action decode_action(std::string_view token);

/// Native deterministic replay state. An unsuccessful step is terminal for this
/// instance: it may already have executed part of a compound game event.
class Game {
public:
    Game();

    /// Consume the next predecoded action, including the startup choices.
    [[nodiscard]] StepResult step(Action action);
    [[nodiscard]] Snapshot snapshot() const noexcept;
    [[nodiscard]] RouteTools route_tools() const noexcept;
    /// Number of paid altar upgrades; an unaffordable menu choice does not count.
    [[nodiscard]] int altar_purchases() const noexcept { return altar_buys_; }
    /// True only while awaiting an altar choice, not a merchant or script choice.
    [[nodiscard]] bool altar_open() const noexcept { return prompt_ == Prompt::altar; }
    [[nodiscard]] bool won() const noexcept { return won_; }
    [[nodiscard]] std::string_view ending() const noexcept;
    [[nodiscard]] std::string_view error() const noexcept { return error_; }

private:
    friend struct SweepTestAccess;
    // Keep floor cells and inventory as direct indices; names only appear at
    // the input boundary. Game copies share the immutable rule tables.
    std::array<std::array<std::uint16_t, 169>, 51> map_;
    std::array<std::int16_t, 64> items_{};
    std::array<detail::Enemy, 65> enemies_;
    std::bitset<169> wizard_traps_;
    std::array<std::int64_t, 96> script_flags_{};
    std::uint64_t auto_done_{};
    std::uint64_t visited_{};
    Stats stats_;
    int floor_, position_;
    Direction direction_{Direction::down};
    int preceding_walk_{-1};
    int starting_choice_{};
    bool prison_reset_{};
    bool escaped_cell_{};
    bool blessed_{};
    enum class Prompt : std::uint8_t { none, bless, elder, merchant, altar, script, help, auto_settings };
    Prompt prompt_{Prompt::none};
    int prompt_pos_{};
    int altar_buys_{};
    std::uint64_t merchant_sold_{};
    bool full_fly_{};
    bool magic_immunity_{true};
    bool no_damage_battle_{};
    bool poisoned_{};
    bool won_{};
    bool auto_battle_{}, auto_wall_{};
    enum class AutoItem : std::uint8_t { off, all, no_potions };
    AutoItem auto_item_{AutoItem::off};
    int choice_base_{}, choice_count_{};
    StepResult result_{StepResult::ok};
    std::string_view error_;

    [[nodiscard]] StepResult fail(StepResult result, std::string_view reason) noexcept;
    [[nodiscard]] StepResult walk(Direction direction);
    [[nodiscard]] StepResult interact(int target);
    [[nodiscard]] StepResult resolve_prompt(int choice);
    [[nodiscard]] StepResult collect(int item);
    [[nodiscard]] StepResult enter_floor(int floor, int position);
    [[nodiscard]] StepResult move_directly(int position);
    [[nodiscard]] StepResult use_item(int item);
    [[nodiscard]] StepResult fly_to(int floor);
    [[nodiscard]] int walk_distance(int floor, int from, int target) const;
    [[nodiscard]] std::int64_t terrain_damage(int floor, int position) const;
    [[nodiscard]] std::uint16_t script_tile(int position) const;
    [[nodiscard]] std::int64_t script_value(unsigned expression) const;
    [[nodiscard]] StepResult run_script(int entry, int position);
    [[nodiscard]] StepResult run_trigger(int position, unsigned trigger);
    [[nodiscard]] StepResult check_automatic();
    [[nodiscard]] StepResult auto_clear();
    [[nodiscard]] bool blocks_auto_clear(int position) const;
    [[nodiscard]] bool can_battle(int enemy) const;
    [[nodiscard]] StepResult forced_battle(int enemy);
    [[nodiscard]] int count_tiles(int floor, std::uint16_t tile) const;
    void move_repulsing_enemies(int position);
    void trigger_wizard_trap(int position);
};

}  // namespace mota51
