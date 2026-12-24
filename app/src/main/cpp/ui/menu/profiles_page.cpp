#include "ui/menu/profiles_page.h"

#include <algorithm>

namespace helix::menu {
namespace {

int numberOf(int general, const Config& config) {
    const std::vector<int> ids = config.generalProfiles();
    return static_cast<int>(std::find(ids.begin(), ids.end(), general) - ids.begin()) + 1;
}

std::string cursorCount(const Profile& profile, const UiState& state) {
    const std::size_t count = state.config.setupOf(profile).cursors.size();
    return count == 1 ? std::string(state.strings(Text::OneCursor))
                      : state.strings(Text::ManyCursors, std::to_string(count));
}

Row loadWhenOpened(const Profile& profile, std::string label) {
    return toggle(std::move(label), profile.on, [id = profile.id](Config& next, int on) {
        if (Profile* saved = next.findProfile(id)) saved->on = on != 0;
    });
}

}  // namespace

std::string nameOf(const Profile& profile, const UiState& state) {
    if (!profile.general()) return profile.app.label;
    return state.strings(Text::ConfigNumber, std::to_string(numberOf(profile.id, state.config)));
}

std::vector<Row> ProfilesPage::rows(const UiState& state) {
    std::vector<Row> rows;
    addThisApp(rows, state);
    addGenerals(rows, state);
    addApps(rows, state);
    return rows;
}

void ProfilesPage::addThisApp(std::vector<Row>& rows, const UiState& state) {
    const Strings& t = state.strings;
    rows.push_back(section(t(Text::AppInFront)));
    if (!state.app) {
        rows.push_back(note(t(Text::NoAppInFront)));
        return;
    }
    const Profile* own = state.config.appProfile(state.app->package);
    rows.push_back(toggle(t(Text::OwnConfig, state.app->label), own && own->on,
                          [app = *state.app](Config& next, int on) {
                              if (on) {
                                  next.enableApp(app);
                              } else if (const Profile* mine = next.appProfile(app.package)) {
                                  next.findProfile(mine->id)->on = false;  // Gardée, au cas où.
                              }
                          }));
    rows.push_back(note(t(Text::OwnConfigNote)));
}

void ProfilesPage::addGenerals(std::vector<Row>& rows, const UiState& state) {
    const Strings& t = state.strings;
    const Config& config = state.config;
    const std::vector<int> ids = config.generalProfiles();
    std::vector<std::string> numbers;
    for (std::size_t i = 1; i <= ids.size(); ++i) numbers.push_back(std::to_string(i));

    rows.push_back(section(t(Text::GeneralConfigs)));
    rows.push_back(choice(t(Text::GeneralConfig), std::move(numbers),
                          numberOf(config.generalProfile, config) - 1,
                          [ids](Config& next, int i) {
                              next.generalProfile = ids[static_cast<std::size_t>(i)];
                          }));
    Row add = button(t(Text::AddConfig), [this] { actions_.addGeneralConfig(); });
    add.enabled = ids.size() < kMaxGeneralConfigs;
    rows.push_back(std::move(add));
    if (ids.size() > 1) {
        const std::string number = std::to_string(numberOf(config.generalProfile, config));
        rows.push_back(dangerButton(t(Text::DeleteConfig, number), t(Text::DeleteAgain),
                                    [this, id = config.generalProfile] {
                                        actions_.removeConfig(id);
                                    }));
    }
    rows.push_back(note(t(Text::GeneralNote)));
}

void ProfilesPage::addApps(std::vector<Row>& rows, const UiState& state) {
    const Strings& t = state.strings;
    std::vector<Row> apps;
    for (const Profile& profile : state.config.profiles) {
        if (profile.general()) continue;
        apps.push_back(link(profile.app.label,
                            profile.on ? cursorCount(profile, state) : t(Text::SummaryOff),
                            [this, id = profile.id] {
                                navigator_.push(std::make_unique<AppProfilePage>(actions_, id));
                            }));
    }
    if (apps.empty()) return;
    std::sort(apps.begin(), apps.end(),
              [](const Row& a, const Row& b) { return a.label < b.label; });
    rows.push_back(section(t(Text::AppConfigs)));
    rows.insert(rows.end(), apps.begin(), apps.end());
}

std::vector<Row> AppProfilePage::rows(const UiState& state) {
    const Strings& t = state.strings;
    const Profile& profile = *state.config.findProfile(id_);
    return {loadWhenOpened(profile, t(Text::LoadWhenOpened)),
            note(cursorCount(profile, state) + ". " + t(Text::EditInTheApp)),
            dangerButton(t(Text::DeleteThisConfig), t(Text::DeleteAgain),
                         [this] { actions_.removeConfig(id_); })};
}

}  // namespace helix::menu
