#pragma once

#include <mutex>
#include <set>
#include <vector>

#include "engine/gesture.h"

namespace helix {

// Quels curseurs doivent montrer qu'ils viennent de cliquer. Relie le thread du moteur, qui
// envoie les gestes, à celui de l'affichage. Toutes les méthodes : tout thread.
class ClickFeedback {
public:
    void setVisible(std::vector<int> cursorIds);  // Vide quand les curseurs sont cachés.
    std::vector<int> visible() const;

    void sent(const Gesture& gesture);
    // Renvoie les curseurs visibles à redessiner.
    std::vector<int> finished(std::uint64_t gestureId, bool completed);
    // Un clic direct a abouti. Vrai si le curseur est à redessiner.
    bool clicked(int cursorId);
    // Vrai une seule fois après un clic de ce curseur.
    bool take(int cursorId);

private:
    mutable std::mutex mutex_;
    std::vector<int> visible_;
    std::uint64_t gestureId_ = 0;
    std::set<int> clicking_;  // Les curseurs du geste en cours.
    std::set<int> clicked_;   // Pas encore montrés.
};

}  // namespace helix
