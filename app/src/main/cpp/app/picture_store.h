#pragma once

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "core/config.h"
#include "core/picture.h"
#include "ui/view.h"

namespace helix {

// Les images à chercher, dans un fichier chacune, à côté des réglages. Thread principal.
class PictureStore final : public Pictures {
public:
    // `configPath` : le fichier des réglages.
    explicit PictureStore(const std::string& configPath);

    // Range l'image et lui donne le prochain numéro de `config`. Vide si le téléphone est plein.
    std::optional<int> add(Picture picture, Config& config);
    const Picture* find(int id) const override;
    // Supprime celles dont plus aucune config ne se sert.
    void clean(const Config& config);

private:
    std::string pathOf(int id) const;

    const std::string base_;  // « settings.txt », auquel s'ajoute « .image3 ».
    // Lues à la première demande. Nul : fichier absent ou illisible.
    mutable std::map<int, std::unique_ptr<const Picture>> loaded_;
    std::set<int> gone_;  // Déjà supprimées.
};

}  // namespace helix
