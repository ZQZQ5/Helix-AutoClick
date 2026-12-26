#include "core/config.h"

#include <algorithm>
#include <utility>

namespace helix {

Point Cursor::swipeTo() const {
    return {clampSafe(position.x + swipeBy.x, 0, 1), clampSafe(position.y + swipeBy.y, 0, 1)};
}

void Cursor::setMotion(Motion next) {
    motion = next;
    // Trop près du bord pour glisser dans ce sens : on part dans l'autre.
    constexpr float kTooShort = 0.1f;
    if (swipes() && length(swipeTo() - position) < kTooShort) swipeBy = swipeBy * -1.f;
}

void Cursor::moveStart(Point to) {
    const Point end = swipeTo();
    position = {clampSafe(to.x, 0, 1), clampSafe(to.y, 0, 1)};
    if (swipes()) swipeBy = end - position;
}

void Cursor::moveSwipeEnd(Point to) {
    swipeBy = Point{clampSafe(to.x, 0, 1), clampSafe(to.y, 0, 1)} - position;
}

const Cursor* Setup::find(int id) const {
    const auto it = std::find_if(cursors.begin(), cursors.end(),
                                 [id](const Cursor& cursor) { return cursor.id == id; });
    return it == cursors.end() ? nullptr : &*it;
}

Cursor* Setup::find(int id) {
    return const_cast<Cursor*>(static_cast<const Setup&>(*this).find(id));
}

int Setup::numberOf(int id) const {
    const Cursor* cursor = find(id);
    return cursor ? static_cast<int>(cursor - cursors.data()) + 1 : 0;
}

Cursor* Setup::addCursor(Point position) {
    if (cursors.size() >= kMaxCursors) return nullptr;
    Cursor cursor;
    cursor.id = nextCursorId++;
    cursor.position = position;
    return &cursors.emplace_back(cursor);
}

bool Setup::removeCursor(int id) {
    const Cursor* removed = find(id);
    if (!removed || cursors.size() == 1) return false;
    cursors.erase(cursors.begin() + (removed - cursors.data()));
    for (Cursor& cursor : cursors) {
        if (cursor.afterCursor != id) continue;
        cursor.trigger = Trigger::Interval;
        cursor.afterCursor = 0;
    }
    return true;
}

bool Setup::sharedTimingOnly() const {
    return std::none_of(cursors.begin(), cursors.end(), [](const Cursor& cursor) {
        return cursor.enabled && cursor.customised();
    });
}

bool Setup::canFollow(int id, int leader) const {
    const Cursor* next = find(leader);
    if (!next || !find(id)) return false;
    // On remonte la chaîne à partir de `leader` : si elle passe par `id`, la boucle se fermerait.
    // Nombre de pas borné, car un fichier abîmé peut déjà contenir une boucle sans `id`.
    for (std::size_t step = 0; next && step < cursors.size(); ++step) {
        if (next->id == id) return false;
        next = next->trigger == Trigger::AfterCursor ? find(next->afterCursor) : nullptr;
    }
    return true;
}

const Profile* Config::findProfile(int id) const {
    const auto it = std::find_if(profiles.begin(), profiles.end(),
                                 [id](const Profile& profile) { return profile.id == id; });
    return it == profiles.end() ? nullptr : &*it;
}

Profile* Config::findProfile(int id) {
    return const_cast<Profile*>(static_cast<const Config&>(*this).findProfile(id));
}

const Profile* Config::appProfile(const std::string& package) const {
    if (package.empty()) return nullptr;
    const auto it = std::find_if(profiles.begin(), profiles.end(), [&](const Profile& profile) {
        return profile.app.package == package;
    });
    return it == profiles.end() ? nullptr : &*it;
}

std::vector<int> Config::generalProfiles() const {
    std::vector<int> ids;
    for (const Profile& profile : profiles) {
        if (profile.general()) ids.push_back(profile.id);
    }
    return ids;
}

bool Config::hasAppProfiles() const {
    return std::any_of(profiles.begin(), profiles.end(),
                       [](const Profile& profile) { return !profile.general() && profile.on; });
}

int Config::profileFor(const std::string& package) const {
    const Profile* own = appProfile(package);
    return own && own->on ? own->id : generalProfile;
}

void Config::activate(int id) {
    Profile* next = findProfile(id);
    if (!next || id == activeProfile) return;
    Setup& live = *this;
    if (Profile* current = findProfile(activeProfile)) current->setup = std::move(live);
    live = std::move(next->setup);
    next->setup = Setup{};
    activeProfile = id;
}

bool Config::enableApp(const AppInfo& app) {
    if (app.package.empty()) return false;
    if (const Profile* own = appProfile(app.package)) {
        Profile& known = *findProfile(own->id);
        known.on = true;
        known.app.label = app.label;  // Il suit la langue du téléphone.
        return true;
    }
    if (profiles.size() - generalProfiles().size() >= kMaxAppConfigs) return false;
    const Setup copy = *this;
    profiles.push_back({nextProfileId++, app, true, copy});
    return true;
}

bool Config::addGeneral() {
    if (generalProfiles().size() >= kMaxGeneralConfigs) return false;
    const Setup copy = setupOf(*findProfile(generalProfile));
    profiles.push_back({nextProfileId, {}, true, copy});
    const bool wasActive = activeProfile == generalProfile;
    generalProfile = nextProfileId++;
    if (wasActive) activate(generalProfile);
    return true;
}

bool Config::removeProfile(int id) {
    const Profile* removed = findProfile(id);
    if (!removed) return false;
    if (removed->general()) {
        const std::vector<int> generals = generalProfiles();
        if (generals.size() == 1) return false;
        if (generalProfile == id) {
            // Sa voisine d'avant prend le relais, ou la suivante pour la première.
            const auto at = std::find(generals.begin(), generals.end(), id);
            generalProfile = at == generals.begin() ? at[1] : at[-1];
        }
    }
    if (activeProfile == id) activate(generalProfile);
    std::erase_if(profiles, [id](const Profile& profile) { return profile.id == id; });
    return true;
}

std::set<int> Config::images() const {
    std::set<int> used;
    const auto collect = [&used](const Setup& setup) {
        for (const Cursor& cursor : setup.cursors) {
            if (cursor.watch.image > 0) used.insert(cursor.watch.image);
        }
    };
    collect(*this);
    for (const Profile& profile : profiles) collect(profile.setup);
    return used;
}

}  // namespace helix
