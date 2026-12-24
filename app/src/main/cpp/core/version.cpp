#include "core/version.h"

#include <charconv>

namespace helix {

std::optional<Version> parseVersion(const std::string& text) {
    const char* at = text.data();
    const char* const end = at + text.size();
    if (at != end && (*at == 'v' || *at == 'V')) ++at;

    int parts[3] = {};
    int count = 0;
    while (count < 3) {
        const auto [next, error] = std::from_chars(at, end, parts[count]);
        if (error != std::errc{} || parts[count] < 0) return std::nullopt;
        ++count;
        at = next;
        if (at == end || *at != '.') break;
        ++at;
    }
    if (at != end || count < 2) return std::nullopt;
    return Version{parts[0], parts[1], parts[2]};
}

std::string toString(const Version& version) {
    return std::to_string(version.major) + '.' + std::to_string(version.minor) + '.' +
           std::to_string(version.patch);
}

}  // namespace helix
