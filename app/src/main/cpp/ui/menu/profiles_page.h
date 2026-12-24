#pragma once

#include <string>
#include <vector>

#include "ui/menu/page.h"

namespace helix::menu {

// Le nom d'une config : « Config 2 », ou celui de son appli.
std::string nameOf(const Profile& profile, const UiState& state);

// Toutes les configs : celle de l'appli affichée, les générales, puis celles des autres applis.
class ProfilesPage final : public Page {
public:
    ProfilesPage(Navigator& navigator, Actions& actions)
        : navigator_(navigator), actions_(actions) {}

    std::string title(const UiState& state) const override {
        return state.strings(Text::Configurations);
    }
    std::vector<Row> rows(const UiState& state) override;

private:
    void addThisApp(std::vector<Row>& rows, const UiState& state);
    void addGenerals(std::vector<Row>& rows, const UiState& state);
    void addApps(std::vector<Row>& rows, const UiState& state);

    Navigator& navigator_;
    Actions& actions_;
};

// La config d'une appli, sans avoir à l'ouvrir.
class AppProfilePage final : public Page {
public:
    AppProfilePage(Actions& actions, int id) : actions_(actions), id_(id) {}

    std::string title(const UiState& state) const override {
        return nameOf(*state.config.findProfile(id_), state);
    }
    std::vector<Row> rows(const UiState& state) override;
    bool alive(const UiState& state) const override {
        return state.config.findProfile(id_) != nullptr;
    }

private:
    Actions& actions_;
    int id_;
};

}  // namespace helix::menu
