#include "app/click_feedback.h"

#include <algorithm>
#include <utility>

namespace helix {

void ClickFeedback::setVisible(std::vector<int> cursorIds) {
    std::lock_guard lock(mutex_);
    visible_ = std::move(cursorIds);
    clicked_.clear();
}

std::vector<int> ClickFeedback::visible() const {
    std::lock_guard lock(mutex_);
    return visible_;
}

void ClickFeedback::sent(const Gesture& gesture) {
    std::lock_guard lock(mutex_);
    gestureId_ = gesture.id;
    clicking_.clear();
    for (const Stroke& stroke : gesture.strokes) clicking_.insert(stroke.cursorId);
}

std::vector<int> ClickFeedback::finished(std::uint64_t gestureId, bool completed) {
    std::lock_guard lock(mutex_);
    std::vector<int> redraw;
    if (gestureId != gestureId_ || !completed) return redraw;
    for (const int id : visible_) {
        // Déjà en attente d'être dessiné : inutile de redemander une image.
        if (clicking_.count(id) != 0 && clicked_.insert(id).second) redraw.push_back(id);
    }
    return redraw;
}

bool ClickFeedback::clicked(int cursorId) {
    std::lock_guard lock(mutex_);
    return std::count(visible_.begin(), visible_.end(), cursorId) != 0 &&
           clicked_.insert(cursorId).second;
}

bool ClickFeedback::take(int cursorId) {
    std::lock_guard lock(mutex_);
    return clicked_.erase(cursorId) != 0;
}

}  // namespace helix
