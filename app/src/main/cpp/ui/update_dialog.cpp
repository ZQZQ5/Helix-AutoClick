#include "ui/update_dialog.h"

#include "ui/icons.h"

namespace helix {
namespace {

using Stage = UpdateFlow::Stage;
using Kind = NoteLine::Kind;

// Cotes en dp.
constexpr float kWidth = 380;
constexpr float kNarrowest = 200;  // En dessous, tout se réduit.
constexpr float kMargin = 16;
constexpr float kPadding = 16;
constexpr float kClose = 50;
constexpr float kAction = 48;
constexpr float kGap = 10;
constexpr float kLeastNotes = 60;  // Place minimale du journal avant de tout réduire.
constexpr float kBullet = 16;      // Retrait du texte derrière une puce.
constexpr float kLeading = 20;
constexpr float kTitleLeading = 24;
constexpr float kNoticeLeading = 17;
constexpr float kBar = 6;
constexpr float kChunk = 0.35f;  // Longueur du morceau qui va et vient, en fraction de la barre.

constexpr float kMaxFontScale = 1.3f;

TextStyle noteStyle(Kind kind, float su) {
    return kind == Kind::Title ? theme::strong(14.5f * su) : theme::body(14 * su);
}

void drawWords(const Painter& p, const UpdateDialog::Words& words, Color color) {
    Rect line = words.line;
    for (const std::string& text : words.lines) {
        p.label(text, words.style, line, color);
        line.y += line.h;
    }
}

}  // namespace

// --- Avancement -------------------------------------------------------------------------------

bool UpdateProgress::visible(const UpdateFlow& update) {
    return update.stage() == Stage::Downloading || update.stage() == Stage::Installing;
}

bool UpdateProgress::step(const UpdateFlow& update, float dt, bool animate) {
    const bool unknown = update.stage() == Stage::Downloading && update.release()->size <= 0;
    if (!unknown) return false;
    phase_ = animate ? std::fmod(phase_ + dt / 1.4f, 1.f) : 0.5f;
    return animate;
}

void UpdateProgress::draw(const Painter& p, Rect area, const UpdateFlow& update,
                          const Strings& strings) const {
    const bool installing = update.stage() == Stage::Installing;
    const bool known = installing || update.release()->size > 0;
    const Rect words{area.x, area.y, area.w, area.h - (kBar + 6) * p.u};
    float room = words.w;
    if (known && !installing) {
        const std::string percent = strings.percent(static_cast<int>(update.progress() * 100));
        const TextStyle style = theme::mono(14 * p.su);
        p.label(percent, style, words, theme::kTextDim, Align::Right);
        room -= p.text.mask(percent, style).advance + 12 * p.u;
    }
    p.label(strings(installing ? Text::UpdateInstalling : Text::UpdateDownloading),
            theme::body(14.5f * p.su), {words.x, words.y, room, words.h}, theme::kText);

    const float h = kBar * p.u;
    const Rect bar{area.x, area.bottom() - h, area.w, h};
    p.canvas.roundRect(bar, h / 2, theme::kSurface3);
    float from = 0;
    float to = installing ? 1 : update.progress();
    if (!known) {
        from = phase_ * (1 + kChunk) - kChunk;
        to = std::min(1.f, from + kChunk);
        from = std::max(0.f, from);
    }
    if (to > from) {
        p.canvas.roundRect({bar.x + bar.w * from, bar.y, bar.w * (to - from), h}, h / 2,
                           theme::kBlueHigh);
    }
}

// --- Fenêtre ----------------------------------------------------------------------------------

bool UpdateDialog::follow(const UiState& state) {
    const UpdateFlow* update = state.update;
    if (!update || update->stage() == Stage::None) {
        open_ = false;
    } else if (!open_ && update->shouldAnnounce(state.config.dismissedUpdate)) {
        open_ = true;
        shown_.snap(state.animate ? 0.f : 1.f);
        scroll_ = {};
        pressed_ = Target::None;
        scrolling_ = false;
    }
    return open_;
}

void UpdateDialog::close() {
    open_ = false;
    view_ = {};  // Inutile de garder l'image du journal fenêtre fermée.
    actions_.dismissUpdate();
}

UpdateDialog::Layout UpdateDialog::layout(const Metrics& metrics, Insets insets,
                                          const UiState& state) {
    const float d = metrics.density;
    const float margin = kMargin * d;
    const Rect room{insets.left + margin, insets.top + margin,
                    std::max(1.f, metrics.size.w - insets.left - insets.right - 2 * margin),
                    std::max(1.f, metrics.size.h - insets.top - insets.bottom - 2 * margin)};
    const float scale = std::min(metrics.fontScale, kMaxFontScale);

    Layout l;
    const float least = 2 * kGap + (kTitleLeading + kLeading) * scale + kLeastNotes +
                        2 * kNoticeLeading * scale + 2 * kGap + kAction + kPadding;
    l.u = d * std::min({1.f, room.w / (kNarrowest * d), room.h / (least * d)});
    l.su = l.u * scale;
    const float u = l.u;
    l.card.w = std::round(std::min(kWidth * u, room.w));
    l.card.x = std::round(room.center().x - l.card.w / 2);

    const float x = l.card.x + kPadding * u;
    const float inner = l.card.w - 2 * kPadding * u;
    const float close = kClose * u;

    const auto wrap = [&](Text text, TextStyle style, float width, float leading) {
        const std::string value = state.strings(text);
        return Words{text_.wrap(value, style, width), style, {x, 0, width, leading * l.su}};
    };
    // À peine trop long, le titre se réduit ; sinon il passe sur deux lignes, à sa taille.
    const float titleW = l.card.right() - close - x;
    TextStyle title = theme::strong(16 * l.su);
    const std::string name = state.strings(Text::UpdateTitle);
    const TextStyle reduced =
        fitted(text_, name, title, titleW, Painter::kSmallest * title.size);
    if (text_.mask(name, reduced).advance <= titleW) title = reduced;
    l.title = wrap(Text::UpdateTitle, title, titleW, kTitleLeading);
    l.notice = wrap(Text::UpdateClosesHelix, theme::body(12.5f * l.su), inner, kNoticeLeading);

    const float header = std::round(2 * kGap * u + l.title.height() + kLeading * l.su);
    const float footer = std::round((2 * kGap + kAction + kPadding) * u + l.notice.height());
    wrapNotes(state.update->release()->notes, inner, u, l.su);
    const float notes =
        std::round(clampSafe(linesHeight_, 0, std::max(0.f, room.h - header - footer)));
    l.card.h = header + notes + footer;
    // Monte légèrement en apparaissant.
    l.card.y = std::round(room.center().y - l.card.h / 2 + (1 - shown_.value()) * 24 * u);

    l.close = {l.card.right() - close, l.card.y, close, close};
    l.title.line.y = l.card.y + kGap * u;
    l.version = {x, l.title.line.y + l.title.height(), l.title.line.w, kLeading * l.su};
    l.notes = {l.card.x, l.card.y + header, l.card.w, notes};
    l.notice.line.y = l.notes.bottom() + kGap * u;
    l.action = {x, l.notice.line.y + l.notice.height() + kGap * u, inner, kAction * u};
    scroll_.limit(std::max(0.f, std::floor(linesHeight_ - notes)));
    return l;
}

void UpdateDialog::wrapNotes(const std::string& notes, float width, float u, float su) {
    if (notes == wrapped_ && width == wrappedWidth_ && su == wrappedScale_) return;
    wrapped_ = notes;
    wrappedWidth_ = width;
    wrappedScale_ = su;
    lines_.clear();
    float y = 14 * u;
    for (const NoteLine& note : readNotes(notes)) {
        const bool title = note.kind == Kind::Title;
        if (!lines_.empty()) y += (title ? 14 : 6) * u;
        const float indent = note.kind == Kind::Item ? kBullet * u : 0;
        bool first = true;
        for (std::string& text : text_.wrap(note.text, noteStyle(note.kind, su), width - indent)) {
            lines_.push_back({std::move(text), note.kind, first, y});
            first = false;
            y += kLeading * su;
        }
    }
    linesHeight_ = lines_.empty() ? 0 : y + 8 * u;
}

UpdateDialog::Target UpdateDialog::hit(const Layout& l, Point p) {
    if (!l.card.contains(p)) return Target::Veil;
    if (l.close.contains(p)) return Target::Close;
    return l.action.contains(p) ? Target::Action : Target::Card;
}

void UpdateDialog::touch(const TouchEvent& event, const Metrics& metrics, Insets insets,
                         const UiState& state) {
    const Layout l = layout(metrics, insets, state);
    switch (event.action) {
        case TouchAction::Down:
            pressed_ = scroll_.hold() ? Target::None : hit(l, event.local);
            scrolling_ = false;
            grab_ = event.local;
            break;

        case TouchAction::Move:
            if (scrolling_) {
                scroll_.drag(event.local.y);
            } else if (pressed_ != Target::None &&
                       length(event.local - grab_) > kDragSlop * metrics.density) {
                pressed_ = Target::None;
                scrolling_ = l.card.contains(grab_);
                if (scrolling_) scroll_.grab(event.local.y);
            }
            break;

        case TouchAction::Up:
        case TouchAction::Cancel: {
            const bool lifted = event.action == TouchAction::Up;
            const Target target = pressed_;
            pressed_ = Target::None;
            if (scrolling_) scroll_.release(lifted && state.animate);
            scrolling_ = false;
            if (!lifted || target != hit(l, event.local)) break;
            if (target == Target::Veil || target == Target::Close) close();
            if (target == Target::Action && !UpdateProgress::visible(*state.update)) {
                actions_.installUpdate();
            }
            break;
        }
    }
}

bool UpdateDialog::draw(Canvas& canvas, const Metrics& metrics, Insets insets,
                        const UiState& state, float dt) {
    const UpdateFlow& update = *state.update;
    const Strings& strings = state.strings;
    shown_.to(1);
    if (state.animate) {
        shown_.step(dt);
    } else {
        shown_.snap(1);
    }
    const bool gliding = scroll_.step(dt, state.animate);
    const bool waiting = progress_.step(update, dt, state.animate);

    const Layout l = layout(metrics, insets, state);
    const float u = l.u;
    const Painter p{canvas, text_, u, l.su};
    canvas.roundRect({0, 0, metrics.size.w, metrics.size.h}, 0,
                     Color{0, 0, 0, 0.62f * shown_.value()});
    canvas.roundRect(l.card, theme::kRadiusXl * u, theme::kSurface);

    drawWords(p, l.title, theme::kText);
    p.label(strings(Text::UpdateVersion, toString(update.release()->version)),
            theme::tag(12.5f * l.su), l.version, theme::kBlueHigh);
    icons::cross(canvas, l.close.center(), u,
                 pressed_ == Target::Close ? theme::kText : theme::kTextDim);
    if (l.notes.h > 0) {
        drawNotes(canvas, l);
        p.divider(l.card.x, l.notes.y - hairline(u), l.card.w);
    }

    drawWords(p, l.notice, theme::kTextDim.fade(0.8f));
    if (UpdateProgress::visible(update)) {
        progress_.draw(p, {l.action.x, l.action.y + 4 * u, l.action.w, l.action.h - 8 * u}, update,
                       strings);
    } else {
        const bool failed = update.stage() == Stage::Failed;
        p.primary(l.action, strings(failed ? Text::UpdateFailed : Text::UpdateNow), 15.7f,
                  pressed_ == Target::Action);
    }
    canvas.roundRectOutline(l.card, theme::kRadiusXl * u, hairline(u), theme::kLineStrong);
    return shown_.moving() || gliding || waiting;
}

void UpdateDialog::drawNotes(Canvas& canvas, const Layout& l) {
    const int width = static_cast<int>(l.notes.w);
    const int height = static_cast<int>(l.notes.h);
    if (view_.width() != width || view_.height() != height) view_.resize(width, height);
    Canvas view = view_.canvas();
    view.clear(theme::kSurface);

    const Painter p{view, text_, l.u, l.su};
    const float x = kPadding * l.u;
    for (const Line& line : lines_) {
        Rect box{x, line.y - scroll_.offset(), l.notes.w - 2 * x, kLeading * l.su};
        if (box.bottom() <= 0 || box.y >= l.notes.h) continue;
        if (line.kind == Kind::Item) {
            if (line.first) {
                view.circle({x + 3 * l.u, box.center().y}, 2 * l.u, theme::kBlueHigh);
            }
            box.x += kBullet * l.u;
            box.w -= kBullet * l.u;
        }
        p.label(line.text, noteStyle(line.kind, l.su), box,
                line.kind == Kind::Title ? theme::kText : theme::kTextDim);
    }
    scroll_.drawEdges(view, l.u);
    canvas.copy(view_, static_cast<int>(l.notes.x), static_cast<int>(l.notes.y));
}

}  // namespace helix
