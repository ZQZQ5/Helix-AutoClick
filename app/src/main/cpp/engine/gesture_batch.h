#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "engine/gesture.h"

namespace helix {

inline constexpr Millis kShortPress{100};  // Au-delà, un appui peut en chevaucher d'autres.
inline constexpr Millis kGap{1};  // Sans vide, Android verrait deux doigts en même temps.
// Un geste coûte environ 13 ms de plus que sa durée : grouper est rentable, mais un geste trop
// long ferait attendre les changements de réglages.
inline constexpr Millis kBatchWindow{60};

// Un geste en construction : lui seul connaît les limites d'Android.
class GestureBatch {
public:
    // Un appui plus long que `maxLength` est accepté, mais seul dans son geste.
    GestureBatch(std::size_t maxStrokes, Millis maxLength)
        : maxStrokes_(maxStrokes), maxLength_(maxLength) {}

    bool empty() const { return strokes_.empty(); }
    // Ce qui est dû avant cette heure a sa place ici.
    Millis window() const { return window_; }

    // Premier début possible à partir de `earliest` ; vide si l'appui ne tient pas dans ce geste.
    std::optional<Millis> startFor(Millis earliest, Millis press) const;
    void add(const Stroke& stroke);
    std::vector<Stroke> take() { return std::move(strokes_); }

private:
    Millis whenFingerFree(Millis at) const;

    const std::size_t maxStrokes_;
    const Millis maxLength_;
    std::vector<Stroke> strokes_;
    Millis length_{0};
    Millis window_ = kBatchWindow;
    Millis shortFree_{0};
};

}  // namespace helix
