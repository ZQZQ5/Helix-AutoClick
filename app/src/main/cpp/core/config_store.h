#pragma once

#include <string>

#include "core/config.h"

// La configuration sur disque, conservée après un redémarrage du téléphone.
// Format texte « clé=valeur », avec une section « [cursor] » par curseur et un numéro de version.
namespace helix {

std::string serialize(const Config& config);

// Ne lève jamais d'erreur : une ligne illisible est ignorée, une valeur hors limites est
// ramenée dans ses bornes, une référence cassée est retirée. Relit aussi l'ancien format
// (version 1, sans section, un seul viseur « target_x » / « target_y »).
Config deserialize(const std::string& text, const Config& defaults);

// `defaults` sert pour ce qui manque, notamment la langue du téléphone au premier lancement.
Config loadConfig(const std::string& path, const Config& defaults);
bool saveConfig(const Config& config, const std::string& path);  // Écriture atomique.

}  // namespace helix
