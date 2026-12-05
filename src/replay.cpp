#include "mota51/replay.hpp"
#include "mota51/game.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <stdexcept>

namespace mota51 {
namespace {

constexpr std::string_view base64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr std::string_view whitespace = " \t\r\n";
constexpr std::size_t action_limit = 1'000'000;

[[noreturn]] void bad(std::string_view message) { throw std::runtime_error(std::string(message)); }

std::string_view trim(std::string_view text) {
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

class Bits {
public:
    explicit Bits(std::string_view source) : source_(source) {}

    unsigned take(unsigned count) {
        unsigned result = 0;
        // LZ-String stores the low bit of each code first, but consumes the
        // six-bit base64 characters from their most significant bit down.
        for (unsigned index = 0; index < count; ++index) {
            if (!remaining_) {
                if (cursor_ >= source_.size()) bad("truncated LZ-String stream");
                const char letter = source_[cursor_++];
                if (letter == '=') {
                    padded_ = true;
                    current_ = 0;
                } else {
                    if (padded_) bad("invalid base64 padding");
                    const auto value = base64.find(letter);
                    if (value == std::string_view::npos) bad("invalid base64 character");
                    current_ = static_cast<unsigned>(value);
                }
                remaining_ = 6;
            }
            result |= ((current_ >> --remaining_) & 1U) << index;
        }
        return result;
    }

private:
    std::string_view source_;
    std::size_t cursor_{};
    unsigned remaining_{}, current_{};
    bool padded_{};
};

std::string decompress(std::string_view source) {
    Bits bits(source);
    // Dictionary entries share their prefix. Never store full expanded copies
    // of every entry: a malicious file can otherwise allocate quadratically.
    struct Entry { unsigned prefix; char letter; char first; };
    std::vector<Entry> dictionary(3);
    auto add = [&](unsigned prefix, char letter) {
        if (dictionary.size() >= action_limit) bad("LZ-String dictionary is too large");
        dictionary.push_back({prefix, letter, prefix ? dictionary[prefix].first : letter});
        return static_cast<unsigned>(dictionary.size() - 1);
    };
    auto literal = [&](unsigned type) {
        const auto code = bits.take(type == 0 ? 8 : 16);
        // The tower header and encoded action grammar are entirely ASCII.
        if (code > 127 || code == 0) bad("non-ASCII value in tower replay");
        return static_cast<char>(code);
    };

    const auto first_type = bits.take(2);
    if (first_type == 2) return {};
    if (first_type > 1) bad("invalid first LZ-String character code");
    const auto first = literal(first_type);
    unsigned previous = add(0, first);
    std::string output(1, first);
    std::string reversed;
    unsigned width = 3, remaining = 4;
    const auto advance = [&]() {
        if (--remaining == 0) remaining = 1U << width++;
    };
    for (;;) {
        auto code = bits.take(width);
        if (code < 2) {
            code = add(0, literal(code));
            advance();
        } else if (code == 2) {
            return output;
        }
        if (code > dictionary.size()) bad("invalid LZ-String dictionary reference");
        const char entry_first = code == dictionary.size() ? dictionary[previous].first : dictionary[code].first;
        add(previous, entry_first);
        advance();
        reversed.clear();
        for (auto prefix = code; prefix != 0; prefix = dictionary[prefix].prefix) {
            if (output.size() + reversed.size() >= maximum_replay_bytes) bad("decompressed replay is too large");
            reversed += dictionary[prefix].letter;
        }
        output.append(reversed.rbegin(), reversed.rend());
        previous = code;
    }
}

class Header {
public:
    explicit Header(std::string_view text) : text_(text) {}

    std::string read_route() {
        bool has_name = false, has_version = false, has_route = false, has_hard = false, has_seed = false;
        std::string route;
        require('{');
        do {
            const auto key = string();
            require(':');
            if (key == "name" && !has_name) {
                has_name = true;
                if (string() != "51") bad("replay is for another tower");
            } else if (key == "version" && !has_version) {
                has_version = true;
                if (string() != "Ver 3.0") bad("replay is for another tower version");
            } else if (key == "hard" && !has_hard) {
                has_hard = true;
                if (!string().empty()) bad("unexpected difficulty in this tower replay");
            } else if (key == "seed" && !has_seed) {
                has_seed = true;
                space();
                // No gameplay rule consumes the seed. Check the metadata's
                // syntax, but do not use it to initialize hero state.
                if (text_.starts_with("null")) text_.remove_prefix(4);
                else {
                    std::int64_t seed{};
                    const auto parsed = std::from_chars(text_.data(), text_.data() + text_.size(), seed);
                    if (parsed.ec != std::errc{}) bad("invalid replay seed");
                    text_.remove_prefix(parsed.ptr - text_.data());
                }
            } else if (key == "route" && !has_route) {
                has_route = true;
                route = string();
            } else {
                bad("unexpected or duplicate replay header field");
            }
        } while (accept(','));
        require('}');
        space();
        if (!text_.empty() || !has_name || !has_version || !has_route || route.empty())
            bad("expected one versioned tower replay object");
        return route;
    }

private:
    std::string_view text_;

    void space() {
        const auto first = text_.find_first_not_of(whitespace);
        text_.remove_prefix(first == std::string_view::npos ? text_.size() : first);
    }

    bool accept(char token) {
        space();
        if (text_.empty() || text_.front() != token) return false;
        text_.remove_prefix(1);
        return true;
    }

    void require(char token) { if (!accept(token)) bad("malformed replay JSON"); }

    std::string string() {
        require('"');
        std::string result;
        while (!text_.empty()) {
            const char letter = text_.front();
            text_.remove_prefix(1);
            if (letter == '"') return result;
            if (static_cast<unsigned char>(letter) < 32) bad("control character in replay JSON");
            if (letter == '\\') {
                if (text_.empty() || std::string_view("\\/\"").find(text_.front()) == std::string_view::npos)
                    bad("unexpected escape in replay header");
                result += text_.front();
                text_.remove_prefix(1);
            } else {
                result += letter;
            }
        }
        bad("unterminated string in replay header");
    }
};

unsigned take_number(std::string_view& input, unsigned fallback) {
    if (input.empty() || input.front() < '0' || input.front() > '9') return fallback;
    unsigned value = 0;
    const auto parsed = std::from_chars(input.data(), input.data() + input.size(), value);
    if (parsed.ec != std::errc{}) bad("out-of-range replay integer");
    input.remove_prefix(parsed.ptr - input.data());
    return value;
}

std::string_view take_string(std::string_view& input, char separator) {
    const auto end = input.find(separator);
    if (end == std::string_view::npos || !end) bad("unterminated replay command argument");
    const auto result = input.substr(0, end);
    input.remove_prefix(end + 1);
    return result;
}

std::string_view direction(char letter) {
    switch (letter) {
        case 'U': return "up";
        case 'D': return "down";
        case 'L': return "left";
        case 'R': return "right";
        default: return {};
    }
}

std::vector<std::string> unpack(std::string_view input) {
    std::vector<std::string> result;
    auto append = [&](std::string token) {
        if (result.size() == action_limit) bad("too many route actions");
        result.push_back(std::move(token));
    };
    constexpr unsigned missing = static_cast<unsigned>(-1);
    while (!input.empty()) {
        const char command = input.front();
        input.remove_prefix(1);
        if (const auto name = direction(command); !name.empty()) {
            auto count = take_number(input, 1);
            if (count > action_limit - result.size() || count == 0) bad("invalid movement run length");
            while (count--) append(std::string(name));
        } else if (command == 'M') {
            const auto coord_x = take_number(input, missing);
            if (input.empty() || input.front() != ':') bad("malformed direct move");
            input.remove_prefix(1);
            const auto coord_y = take_number(input, missing);
            if (coord_x > 12 || coord_y > 12) bad("invalid direct-move coordinate");
            append("move:" + std::to_string(coord_x) + ':' + std::to_string(coord_y));
        } else if (command == 'C') {
            const auto choice = take_number(input, missing);
            if (choice == missing) bad("missing choice index");
            append("choices:" + std::to_string(choice));
        } else if (command == 'T') {
            append("turn");
        } else if (command == 't') {
            const auto facing = take_string(input, ':');
            if (facing.size() != 1 || direction(facing.front()).empty()) bad("invalid facing");
            append("turn:" + std::string(direction(facing.front())));
        } else if (command == 'F') {
            append("fly:" + std::string(take_string(input, ':')));
        } else if (command == 'I') {
            const auto item = detail::replay_item_name(take_string(input, ':'));
            append("item:" + std::string(item));
        } else if (command == '(') {
            append(std::string(take_string(input, ')')));
        } else {
            bad("unsupported command in compact H5 route");
        }
    }
    return result;
}

}  // namespace

std::vector<std::string> read_replay(std::string_view contents) {
    if (contents.size() > maximum_replay_bytes) bad("replay file is too large");
    contents = trim(contents);
    if (contents.empty()) bad("empty replay");
    if (contents.starts_with('{')) return unpack(decompress(Header(contents).read_route()));
    const auto single_kind = decode_action(contents).kind;
    const bool single_plain_token =
        single_kind != Action::Kind::invalid && single_kind != Action::Kind::unsupported;
    if (!single_plain_token &&
        contents.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=") ==
            std::string_view::npos) {
        const auto raw = decompress(contents);
        return unpack(decompress(Header(raw).read_route()));
    }
    std::vector<std::string> result;
    while (!contents.empty()) {
        const auto newline = contents.find('\n');
        auto line = contents.substr(0, newline);
        line = trim(line.substr(0, line.find('#')));
        if (!line.empty()) {
            if (result.size() == action_limit) bad("too many route actions");
            result.emplace_back(line);
        }
        if (newline == std::string_view::npos) break;
        contents.remove_prefix(newline + 1);
    }
    return result;
}

}  // namespace mota51
