#pragma once

#include <string>

#include "core/version.h"

namespace helix {

// La section d'une version dans un journal au format de CHANGELOG.md, sans son titre. Vide si la
// version n'y figure pas.
std::string notesOf(const std::string& changelog, const Version& version);

// Le CHANGELOG.md du projet, tel qu'il était à la compilation.
const std::string& changelog();

}  // namespace helix
