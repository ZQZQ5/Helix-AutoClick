#include "engine/gesture_batch.h"

#include <algorithm>

namespace helix {

std::optional<Millis> GestureBatch::startFor(Millis earliest, Millis press) const {
    if (strokes_.size() >= maxStrokes_) return std::nullopt;
    if (press <= kShortPress) earliest = std::max(earliest, shortFree_);
    const Millis start = whenFingerFree(earliest);
    if (!empty() && std::max(length_, start + press) > maxLength_) return std::nullopt;
    return start;
}

void GestureBatch::add(const Stroke& stroke) {
    strokes_.push_back(stroke);
    length_ = std::max(length_, stroke.end());
    if (stroke.press <= kShortPress) {
        shortFree_ = stroke.end() + kGap;
    } else {
        // Aucun autre doigt ne peut partir avant la fin du geste : autant y mettre les suivants.
        window_ = std::max(window_, stroke.end());
    }
}

// Un appui qui commence après `at` compte aussi : un appui long le croiserait.
Millis GestureBatch::whenFingerFree(Millis at) const {
    std::size_t down = 0;
    Millis firstUp = kMaxGestureLength;
    for (const Stroke& stroke : strokes_) {
        if (stroke.end() < at) continue;
        ++down;
        firstUp = std::min(firstUp, stroke.end());
    }
    return down < kMaxSimultaneousStrokes ? at : whenFingerFree(firstUp + kGap);
}

}  // namespace helix
