#include "engine/image_watch.h"

#include <utility>

namespace helix {

void ImageWatch::setPlan(const ClickPlan& plan, Size screen, Rect helix, const Find& find) {
    std::map<int, std::shared_ptr<const Pattern>> kept;
    std::vector<Watched> watched;
    for (const CursorPlan& cursor : plan) {
        const ScreenCondition& wanted = cursor.watch;
        if (!wanted.active() || wanted.target != Target::Image) continue;
        std::shared_ptr<const Pattern>& pattern = kept[wanted.image];
        if (!pattern) {
            if (const auto known = patterns_.find(wanted.image); known != patterns_.end()) {
                pattern = known->second;
            } else if (const Picture* picture = find(wanted.image)) {
                pattern = std::make_shared<const Pattern>(*picture);
            }
        }
        // Image perdue : jamais vue, donc jamais de clic.
        if (pattern) watched.push_back({cursor.id, pattern, wanted.clickAt, wanted.clicksOnTarget() && !cursor.onlyLooks});
    }
    patterns_ = std::move(kept);
    const std::lock_guard lock(mutex_);
    watched_ = std::move(watched);
    screen_ = screen;
    helix_ = helix;
}

bool ImageWatch::active() const {
    const std::lock_guard lock(mutex_);
    return !watched_.empty();
}

std::vector<ScreenSample> ImageWatch::sample(const ScreenImage& image) {
    std::vector<Watched> watched;
    Rect helix;
    {
        // La recherche est longue : jamais sous le verrou, que le thread principal attendrait.
        const std::lock_guard lock(mutex_);
        if (watched_.empty() || !image.readable() || static_cast<float>(image.width) != screen_.w ||
            static_cast<float>(image.height) != screen_.h) {
            return {};
        }
        watched = watched_;
        helix = helix_;
    }
    const Pyramid screen(image.pixels, image.width, image.height, image.stride);
    std::vector<ScreenSample> samples;
    for (const Watched& w : watched) {
        ScreenSample sample{w.cursorId, 0, 0, {}};
        if (const std::optional<Match> match = findPicture(screen, *w.pattern)) {
            sample.at = {std::floor(static_cast<float>(match->x) + w.click.x * static_cast<float>(w.pattern->width())),
                         std::floor(static_cast<float>(match->y) + w.click.y * static_cast<float>(w.pattern->height()))};
            // Sous le panneau, un clic toucherait Helix.
            const bool blocked = w.clicksThere && helix.contains(sample.at);
            sample.score = blocked ? 0 : match->score;
        }
        samples.push_back(sample);
    }
    return samples;
}

}  // namespace helix
