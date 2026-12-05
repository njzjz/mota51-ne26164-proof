#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace mota51 {

inline constexpr std::size_t maximum_replay_bytes = 16 * 1024 * 1024;

/// Load plain-text actions or an original game .h5route. The latter has an
/// LZ-String/base64 wrapper around a versioned JSON object and compressed route.
/// Throws std::runtime_error on malformed, foreign, or oversized files.
[[nodiscard]] std::vector<std::string> read_replay(std::string_view contents);

}  // namespace mota51
