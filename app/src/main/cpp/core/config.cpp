#include "core/config.h"

#include <algorithm>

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

const Cursor* Config::find(int id) const {
    const auto it = std::find_if(cursors.begin(), cursors.end(),
                                 [id](const Cursor& cursor) { return cursor.id == id; });
    return it == cursors.end() ? nullptr : &*it;
}

Cursor* Config::find(int id) {
    return const_cast<Cursor*>(static_cast<const Config&>(*this).find(id));
}

int Config::numberOf(int id) const {
    const Cursor* cursor = find(id);
    return cursor ? static_cast<int>(cursor - cursors.data()) + 1 : 0;
}

Cursor* Config::addCursor(Point position) {
    if (cursors.size() >= kMaxCursors) return nullptr;
    Cursor cursor;
    cursor.id = nextCursorId++;
    cursor.position = position;
    return &cursors.emplace_back(cursor);
}

bool Config::removeCursor(int id) {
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

bool Config::sharedTimingOnly() const {
    return std::none_of(cursors.begin(), cursors.end(), [](const Cursor& cursor) {
        return cursor.enabled && cursor.customised();
    });
}

bool Config::canFollow(int id, int leader) const {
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

}  // namespace helix
