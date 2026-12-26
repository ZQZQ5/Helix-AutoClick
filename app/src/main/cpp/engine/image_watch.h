#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "engine/click_plan.h"
#include "engine/color_watch.h"
#include "engine/image_search.h"

namespace helix {

// Retrouve sur les captures l'image de chaque curseur qui en attend une.
// setPlan() vient du thread principal, sample() du thread de capture.
class ImageWatch {
public:
    // L'image de ce numéro ; nul si elle a disparu.
    using Find = std::function<const Picture*(int)>;

    // `helix` : le panneau. Un endroit dessous n'est pas à cliquer.
    void setPlan(const ClickPlan& plan, Size screen, Rect helix, const Find& find);
    bool active() const;
    // Vide si l'image n'a pas la taille de cet écran : elle date d'avant ou d'après une rotation.
    std::vector<ScreenSample> sample(const ScreenImage& image);

private:
    struct Watched {
        int cursorId;
        std::shared_ptr<const Pattern> pattern;
        Point click;  // En fraction de l'image.
        bool clicksThere;
    };
    mutable std::mutex mutex_;
    std::vector<Watched> watched_;
    std::map<int, std::shared_ptr<const Pattern>> patterns_;  // Préparer une image prend un moment.
    Size screen_{};
    Rect helix_{};
};

}  // namespace helix
