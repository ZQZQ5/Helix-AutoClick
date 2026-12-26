#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace helix {

// Les pauses d'une vidéo, qui ne doivent pas s'y voir. Instants en microsecondes, sur l'horloge des
// images. Aucun thread : à protéger par celui qui s'en sert.
class Pauses {
public:
    void begin(std::int64_t at);  // Sans effet si une pause est déjà en cours.
    void end(std::int64_t at);
    bool now() const { return !pauses_.empty() && !pauses_.back().end; }

    // Temps passé en pause avant cet instant, pause en cours comprise.
    std::int64_t before(std::int64_t at) const;
    // Où ranger dans la vidéo ce qui a été filmé à cet instant ; vide pendant une pause.
    std::optional<std::int64_t> place(std::int64_t at) const;
    // L'encodeur met quelques images à s'arrêter. Chacune sert de base à la suivante : les jeter
    // figerait l'image à la reprise, jusqu'à la prochaine complète. Celles du tout début d'une pause
    // sont donc gardées, serrées au point de ne pas se voir. Vide au-delà.
    std::optional<std::int64_t> squeeze(std::int64_t at) const;

private:
    struct Pause {
        std::int64_t begin;
        std::optional<std::int64_t> end;
    };
    std::vector<Pause> pauses_;  // Dans l'ordre, sans chevauchement.
};

}  // namespace helix
