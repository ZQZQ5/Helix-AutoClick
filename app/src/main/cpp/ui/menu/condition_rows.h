#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// Ce qu'attend une condition, en deux mots : « Couleur », ou « « Acheter » ».
std::string summaryOf(const ScreenCondition& condition, const UiState& state);

// Les lignes qui disent quoi chercher, et comment le choisir à l'écran. Les mêmes pour un curseur et pour
// un scénario.
void addTargetRows(std::vector<Row>& rows, const UiState& state, Navigator& navigator, Actions& actions,
                   const ConditionRef& ref);

// Les deux façons de remplir une condition : là ou pas là, à partir de ou jusqu'à.
std::vector<std::string> ruleNames(const ScreenCondition& condition, const UiState& state);

}  // namespace helix::menu
