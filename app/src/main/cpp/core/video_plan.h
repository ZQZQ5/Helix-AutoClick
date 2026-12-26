#pragma once

#include <vector>

#include "core/config.h"
#include "core/geometry.h"

namespace helix {

// Ce qu'on demande à l'encodeur vidéo du téléphone.
struct VideoFormat {
    int width = 0;  // En pixels, toujours pairs.
    int height = 0;
    int fps = 0;
    int bitrate = 0;  // En bits par seconde.

    friend bool operator==(const VideoFormat&, const VideoFormat&) = default;
};

// Les formats à essayer pour filmer cet écran, du meilleur au plus modeste : chaque téléphone a ses
// limites, que seul un essai révèle. Vide si l'écran n'a pas de taille.
std::vector<VideoFormat> videoFormats(Size screen, const Recording& options);

}  // namespace helix
