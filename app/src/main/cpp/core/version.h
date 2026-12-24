#pragma once

#include <compare>
#include <optional>
#include <string>

namespace helix {

// « 0.3.0 »
struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;

    friend auto operator<=>(const Version&, const Version&) = default;
};

// Accepte « 0.3 », « 0.3.0 » et « v0.3.0 ». Vide pour tout le reste, y compris les versions
// d'essai (« 0.3.0-beta ») : elles ne se proposent pas toutes seules.
std::optional<Version> parseVersion(const std::string& text);
std::string toString(const Version& version);

}  // namespace helix
