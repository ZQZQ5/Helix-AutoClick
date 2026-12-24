#pragma once

#include <vector>

#include "engine/gesture.h"

namespace helix {

// Les points par où passe le doigt, à parcourir à vitesse constante pendant Stroke::press : Android
// ne sait rien faire d'autre. Pour rester sur place avant ou après un glissement, le doigt fait donc
// des allers-retours de quelques pixels, bien moins que ce que les applis prennent pour un mouvement.
// Un seul point pour un appui sur place.
std::vector<Point> strokePath(const Stroke& stroke);

}  // namespace helix
