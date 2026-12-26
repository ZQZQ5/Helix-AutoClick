#include "i18n/strings.h"

#include <array>
#include <utility>

namespace helix {
namespace {

struct Entry {
    const char* french;
    const char* english;
};

constexpr std::array kEntries = {
#define X(id, fr, en) Entry{fr, en},
    HELIX_TEXTS(X)
#undef X
};

}  // namespace

const char* Strings::operator()(Text id) const {
    const Entry& entry = kEntries[static_cast<std::size_t>(id)];
    return language_ == Language::French ? entry.french : entry.english;
}

std::string Strings::operator()(Text id, const std::string& value) const {
    std::string text = (*this)(id);
    if (const auto at = text.find("{}"); at != std::string::npos) text.replace(at, 2, value);
    return text;
}

std::string Strings::number(Duration duration) const {
    return formatNumber(duration, decimalSeparator());
}

std::string Strings::duration(Duration duration) const {
    return number(duration) + " " + unitLabel(duration.unit);
}

std::string Strings::wait(Duration from, const Spread& spread) const {
    if (!spread.on || spread.upTo.ms == from.ms) return duration(from);
    Duration to = spread.upTo;
    if (to.ms < from.ms) std::swap(from, to);
    if (from.unit == to.unit) return number(from) + "–" + duration(to);
    return duration(from) + " – " + duration(to);
}

std::string Strings::percent(int value) const {
    return std::to_string(value) + (language_ == Language::French ? " %" : "%");
}

std::string Strings::count(std::int64_t value) const {
    std::string digits = std::to_string(value);
    const std::size_t first = value < 0 ? 1 : 0;
    for (std::size_t i = digits.size(); i > first + 3;) {
        i -= 3;
        digits.insert(i, language_ == Language::French ? "\u00A0" : ",");
    }
    return digits;
}

std::string Strings::clickRate(std::int64_t intervalMs) const {
    const bool french = language_ == Language::French;
    if (intervalMs <= 0) return french ? "vitesse max" : "max speed";
    struct Period {
        std::int64_t ms;
        const char* french;
        const char* english;
    };
    constexpr Period kPeriods[] = {{1'000, "s", "s"},
                                   {60'000, "min", "min"},
                                   {3'600'000, "h", "h"},
                                   {86'400'000, "jour", "day"}};
    for (const Period& p : kPeriods) {
        if (intervalMs > p.ms) continue;
        // En dixièmes, arrondis au plus proche ; la décimale n'aide plus au-delà de 10.
        const std::int64_t tenths = (p.ms * 10 + intervalMs / 2) / intervalMs;
        std::string text = std::to_string(tenths >= 100 ? (tenths + 5) / 10 : tenths / 10);
        if (tenths < 100 && tenths % 10 != 0) {
            text += decimalSeparator();
            text += std::to_string(tenths % 10);
        }
        // Le français met le singulier jusqu'à 2 exclu, l'anglais seulement pour 1.
        const bool one = french ? tenths < 20 : tenths == 10;
        text += french ? (one ? " clic/" : " clics/") : (one ? " click/" : " clicks/");
        return text + (french ? p.french : p.english);
    }
    return {};
}

}  // namespace helix
