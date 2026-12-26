#include "engine/text_watch.h"

#include <utility>

namespace helix {

Rect roomAround(const Rect& number, Size screen) {
    constexpr float kLeast = 48;  // Plus petit, rien ne se lit.
    const float side = std::max(3 * number.h, number.w / 2);
    const float above = std::max(number.h * 0.6f, (kLeast - number.h) / 2);
    const float left = clampSafe(std::floor(number.x - side), 0, screen.w);
    const float top = clampSafe(std::floor(number.y - above), 0, screen.h);
    return {left, top, clampSafe(std::ceil(number.right() + side), left, screen.w) - left,
            clampSafe(std::ceil(number.bottom() + above), top, screen.h) - top};
}

void TextWatch::setPlan(const ClickPlan& plan, Size screen, Rect helix) {
    std::vector<Watched> watched;
    for (const CursorPlan& cursor : plan) {
        const ScreenCondition& wanted = cursor.watch;
        if (!wanted.seeksText() || wanted.text.empty()) continue;
        Watched w{cursor.id, wanted.text, std::nullopt, wanted.clicksOnTarget() && !cursor.onlyLooks};
        if (wanted.readsNumber) {
            w.number = Rect{wanted.zone.x * screen.w, wanted.zone.y * screen.h, wanted.zone.w * screen.w,
                            wanted.zone.h * screen.h};
        }
        watched.push_back(std::move(w));
    }
    const std::lock_guard lock(mutex_);
    watched_ = std::move(watched);
    screen_ = screen;
    helix_ = helix;
}

bool TextWatch::active() const {
    const std::lock_guard lock(mutex_);
    return !watched_.empty();
}

std::optional<Rect> TextWatch::area(Size image) const {
    const std::lock_guard lock(mutex_);
    if (watched_.empty() || image != screen_) return std::nullopt;
    std::optional<Rect> all;
    for (const Watched& w : watched_) {
        if (!w.number) return Rect{0, 0, image.w, image.h};  // Il peut être n'importe où.
        const Rect room = roomAround(*w.number, image);
        if (!all) {
            all = room;
            continue;
        }
        const float x = std::min(all->x, room.x);
        const float y = std::min(all->y, room.y);
        all = Rect{x, y, std::max(all->right(), room.right()) - x, std::max(all->bottom(), room.bottom()) - y};
    }
    return all;
}

std::vector<ScreenSample> TextWatch::sample(const Words& words, Size image) const {
    const std::lock_guard lock(mutex_);
    if (image != screen_) return {};
    std::vector<ScreenSample> samples;
    for (const Watched& w : watched_) {
        ScreenSample sample;
        sample.cursorId = w.cursorId;
        if (w.number) {
            sample.number = numberAt(words, *w.number);
        } else if (const std::optional<Rect> box = findText(words, w.text)) {
            sample.at = {std::floor(box->center().x), std::floor(box->center().y)};
            // Sous le panneau, un clic toucherait Helix.
            sample.score = w.clicksThere && helix_.contains(sample.at) ? 0.f : 1.f;
        }
        samples.push_back(sample);
    }
    return samples;
}

}  // namespace helix
