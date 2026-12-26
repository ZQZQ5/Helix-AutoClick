#include "core/duration.h"

#include <cstdio>
#include <algorithm>

namespace helix {

std::int64_t millisPer(Unit unit) {
    switch (unit) {
        case Unit::Milliseconds: return 1;
        case Unit::Seconds: return 1'000;
        case Unit::Minutes: return 60'000;
        case Unit::Hours: return 3'600'000;
    }
    return 1;
}

const char* unitLabel(Unit unit) {
    switch (unit) {
        case Unit::Milliseconds: return "ms";
        case Unit::Seconds: return "s";
        case Unit::Minutes: return "min";
        case Unit::Hours: return "h";
    }
    return "";
}

std::string formatNumber(Duration duration, char decimalSeparator) {
    // Tout en entiers : un flottant afficherait « 0,1 » en « 0,100000001 » ou perdrait des ms.
    const std::int64_t per = millisPer(duration.unit);
    const std::int64_t rest = (duration.ms % per * 1000 + per / 2) / per;
    const std::int64_t whole = duration.ms / per + rest / 1000;  // 0,9996 s'arrondit à 1.
    const std::int64_t thousandths = rest % 1000;
    std::string text = std::to_string(whole);
    if (thousandths == 0) return text;

    std::string decimals = std::to_string(1000 + thousandths).substr(1);  // Garde les zéros de tête.
    decimals.erase(decimals.find_last_not_of('0') + 1);
    return text + decimalSeparator + decimals;
}

std::string clockTime(int seconds) {
    char text[40];
    const int hours = seconds / 3600;
    if (hours > 0) {
        std::snprintf(text, sizeof text, "%d:%02d:%02d", hours, seconds / 60 % 60, seconds % 60);
    } else {
        std::snprintf(text, sizeof text, "%d:%02d", seconds / 60, seconds % 60);
    }
    return text;
}

Duration parseDuration(const std::string& text, Unit unit) {
    const std::int64_t per = millisPer(unit);
    const std::int64_t maxWhole = kMaxDurationMs / per;
    std::int64_t whole = 0;
    std::int64_t fraction = 0;
    std::int64_t scale = 1;
    bool decimals = false;
    for (const char c : text) {
        if (c == ',' || c == '.') {
            decimals = true;
        } else if (c >= '0' && c <= '9') {
            const int digit = c - '0';
            if (!decimals) {
                whole = std::min(whole * 10 + digit, maxWhole);  // Plafonné ici : pas de débordement.
            } else if (scale < 1000) {
                fraction = fraction * 10 + digit;
                scale *= 10;
            }
        }
    }
    const std::int64_t ms = whole * per + (fraction * per + scale / 2) / scale;
    return {std::min(ms, kMaxDurationMs), unit};
}

}  // namespace helix
