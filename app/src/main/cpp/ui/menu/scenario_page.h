#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// Ce qui fait jouer un scénario, en deux mots.
std::string summaryOf(const Scenario& scenario, const UiState& state);

// Un scénario : si l'écran montre ceci, faire cela, puis recommencer.
class ScenarioPage final : public Page {
public:
    ScenarioPage(Navigator& navigator, Actions& actions, int id)
        : navigator_(navigator), actions_(actions), id_(id) {}

    std::string title(const UiState& state) const override {
        return state.strings(Text::ScenarioNumber, std::to_string(state.config.numberOfScenario(id_)));
    }
    std::vector<Row> rows(const UiState& state) override;
    bool alive(const UiState& state) const override {
        return state.config.findScenario(id_) != nullptr;
    }

private:
    void addConditions(std::vector<Row>& rows, const Scenario& scenario, const UiState& state);
    void addSteps(std::vector<Row>& rows, const Scenario& scenario, const UiState& state);
    void addNewStep(std::vector<Row>& rows, const Scenario& scenario, const UiState& state);
    void addAfter(std::vector<Row>& rows, const Scenario& scenario, const UiState& state);
    Row stepRow(const Step& step, std::size_t index, const UiState& state);

    Navigator& navigator_;
    Actions& actions_;
    int id_;
};

// Une de ses conditions.
class ConditionPage final : public Page {
public:
    ConditionPage(Navigator& navigator, Actions& actions, ConditionRef ref)
        : navigator_(navigator), actions_(actions), ref_(ref) {}

    std::string title(const UiState& state) const override;
    std::vector<Row> rows(const UiState& state) override;
    bool alive(const UiState& state) const override { return state.config.find(ref_) != nullptr; }

private:
    Navigator& navigator_;
    Actions& actions_;
    ConditionRef ref_;
};

// Le curseur que doit jouer une nouvelle action. Rien ne change tant qu'aucun n'est choisi.
class PickCursorPage final : public Page {
public:
    PickCursorPage(Navigator& navigator, int scenario) : navigator_(navigator), scenario_(scenario) {}

    std::string title(const UiState& state) const override { return state.strings(Text::StepCursor); }
    std::vector<Row> rows(const UiState& state) override;
    bool alive(const UiState& state) const override {
        return state.config.findScenario(scenario_) != nullptr;
    }

private:
    Navigator& navigator_;
    int scenario_;
};

// Une de ses actions.
class StepPage final : public Page {
public:
    StepPage(Navigator& navigator, Actions& actions, int scenario, std::size_t index)
        : navigator_(navigator), actions_(actions), scenario_(scenario), index_(index) {}

    std::string title(const UiState& state) const override;
    std::vector<Row> rows(const UiState& state) override;
    bool alive(const UiState& state) const override { return find(state.config) != nullptr; }

private:
    const Step* find(const Setup& setup) const;
    void addCursor(std::vector<Row>& rows, const Step& step, const UiState& state);

    Navigator& navigator_;
    Actions& actions_;
    int scenario_;
    std::size_t index_;
};

}  // namespace helix::menu
