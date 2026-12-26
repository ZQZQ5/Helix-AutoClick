#include "core/pauses.h"

#include <algorithm>

namespace helix {
namespace {
constexpr std::int64_t kStopping = 500'000;
constexpr std::int64_t kSqueeze = 20;  // Une demi-seconde tient en 25 ms.
}  // namespace

void Pauses::begin(std::int64_t at) {
    if (!now()) pauses_.push_back({at, std::nullopt});
}

void Pauses::end(std::int64_t at) {
    if (now()) pauses_.back().end = std::max(at, pauses_.back().begin);
}

std::int64_t Pauses::before(std::int64_t at) const {
    std::int64_t total = 0;
    for (const Pause& pause : pauses_) {
        if (pause.begin >= at) break;
        total += std::min(at, pause.end.value_or(at)) - pause.begin;
    }
    return total;
}

std::optional<std::int64_t> Pauses::place(std::int64_t at) const {
    for (const Pause& pause : pauses_) {
        if (at >= pause.begin && (!pause.end || at < *pause.end)) return std::nullopt;
    }
    return at - before(at);
}

std::optional<std::int64_t> Pauses::squeeze(std::int64_t at) const {
    for (const Pause& pause : pauses_) {
        if (at < pause.begin || (pause.end && at >= *pause.end)) continue;
        if (at - pause.begin > kStopping) return std::nullopt;
        return pause.begin - before(pause.begin) + (at - pause.begin) / kSqueeze;
    }
    return std::nullopt;
}

}  // namespace helix
