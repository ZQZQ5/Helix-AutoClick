#include "ui/menu/host.h"

#include "ui/icons.h"

namespace helix::menu {
namespace {

// Cotes en dp.
constexpr float kWidth = 380;
constexpr float kNarrowest = 280;  // En dessous, tout se réduit.
constexpr float kSideMargin = 12;
constexpr float kHeader = 50;
// Marges de la partie qui défile : ses angles droits restent dans l'arrondi de la carte.
constexpr float kViewSide = 1.5f;
constexpr float kViewBottom = 8;

constexpr float kMaxFontScale = 1.2f;
constexpr float kSlowest = 40;  // En pixels par seconde : en dessous, plus d'élan.

using Kind = Row::Kind;

}  // namespace

const PlacedRow* Host::Layout::find(const std::string& label) const {
    for (const PlacedRow& placed : rows) {
        if (placed.row.label == label) return &placed;
    }
    return nullptr;
}

// --- Pile de pages ----------------------------------------------------------------------------

void Host::open(std::unique_ptr<Page> first) {
    stack_.clear();
    push(std::move(first));
}

void Host::push(std::unique_ptr<Page> page) {
    stack_.push_back({});
    top().page = std::move(page);
    forgetTouch();
}

void Host::pop() {
    if (stack_.size() < 2) return;
    closing_ = std::move(top().page);
    stack_.pop_back();
    forgetTouch();
}

void Host::dropDeadPages(const UiState& state) {
    for (std::size_t i = 1; i < stack_.size(); ++i) {
        if (stack_[i].page->alive(state)) continue;
        while (stack_.size() > i) pop();
    }
}

void Host::forgetTouch() {
    pressed_ = {};
    gesture_ = Gesture::None;
    velocity_ = 0;
    armed_.clear();
}

void Host::close() {
    forgetTouch();
    rows_ = {};  // Plusieurs Mo : inutile de les garder menu fermé.
    actions_.closeMenu();
}

void Host::edit(const UiState& state, const std::function<void(Config&)>& change, bool final) {
    Config next = state.config;
    change(next);
    actions_.applyConfig(next, final);
}

std::string Host::title(const UiState& state) {
    dropDeadPages(state);
    return top().page->title(state);
}

// --- Mise en page -----------------------------------------------------------------------------

Host::Layout Host::layout(const Metrics& metrics, const UiState& state) {
    dropDeadPages(state);
    const Size screen = metrics.size;
    const float d = metrics.density;
    // Sur un petit écran, toute la hauteur compte.
    const float marginY = clampSafe(screen.h / d - 560, 12, 40) * d;
    const Size room{std::max(1.f, screen.w - 2 * kSideMargin * d),
                    std::max(1.f, screen.h - 2 * marginY)};

    Layout l;
    l.u = d * std::min(1.f, room.w / (kNarrowest * d));
    Size wanted{kWidth, 0};
    Body* body = top().page->body();
    if (body) {
        wanted = body->size({room.w / l.u, room.h / l.u - kHeader});
        l.u *= std::min(1.f, room.h / ((kHeader + wanted.h) * l.u));
    }
    l.su = l.u * std::min(metrics.fontScale, kMaxFontScale);
    l.card.w = std::round(std::min(wanted.w * l.u, room.w));
    l.card.x = std::round((screen.w - l.card.w) / 2);

    float content = wanted.h * l.u;
    if (!body) {
        l.rows = placeRows(text_, {l.card.x, l.card.w, l.u, l.su}, top().page->rows(state));
        content = (l.rows.empty() ? 0 : l.rows.back().rect.bottom()) + kViewBottom * l.u;
    }
    placeCard(l, screen, content, marginY);

    const Point scrolled{0, l.viewport.y - std::round(top().scroll.value())};
    for (PlacedRow& placed : l.rows) placed.shift(scrolled);
    if (body) l.bodyZones = body->zones(l.body, l.u);
    return l;
}

void Host::placeCard(Layout& l, Size screen, float content, float marginY) {
    const float header = std::round(kHeader * l.u);
    l.card.h = std::round(std::min(header + content, screen.h - 2 * marginY));

    Entry& entry = top();
    if (entry.screen.w != screen.w || entry.screen.h != screen.h) {
        entry.screen = screen;
        entry.top = std::round((screen.h - l.card.h) / 2);
    }
    l.card.y = std::round(clampSafe(entry.top, marginY, screen.h - marginY - l.card.h));

    l.header = {l.card.x, l.card.y, l.card.w, header};
    l.close = {l.card.right() - header, l.card.y, header, header};
    if (stack_.size() > 1) l.back = {l.card.x, l.card.y, std::round(l.card.w * 0.7f), header};

    l.body = {l.card.x, l.header.bottom(), l.card.w, l.card.h - header};
    const float side = std::round(kViewSide * l.u);
    l.viewport = {l.body.x + side, l.body.y, l.body.w - 2 * side,
                  l.body.h - std::round(kViewBottom * l.u)};
    l.maxScroll = std::max(0.f, std::floor(header + content - l.card.h));
    if (entry.scroll.value() > l.maxScroll) entry.scroll.snap(l.maxScroll);
    if (entry.scroll.target() > l.maxScroll) entry.scroll.to(l.maxScroll);
}

// --- Toucher ----------------------------------------------------------------------------------

Host::Target Host::hit(const Layout& l, Point p) {
    using Area = Target::Area;
    if (!l.card.contains(p)) return {Area::Outside};
    if (l.close.contains(p)) return {Area::Close};
    if (l.back.contains(p)) return {Area::Back};
    for (const Body::Zone& zone : l.bodyZones) {
        if (zone.rect.contains(p)) return {Area::Body, 0, zone.id};
    }
    if (!l.viewport.contains(p)) return {Area::Card};
    for (std::size_t i = 0; i < l.rows.size(); ++i) {
        const PlacedRow& placed = l.rows[i];
        for (std::size_t z = 0; placed.row.enabled && z < placed.zones.size(); ++z) {
            if (!placed.zones[z].contains(p)) continue;
            return {Area::Row, static_cast<int>(i), static_cast<int>(z)};
        }
    }
    return {Area::Card};
}

void Host::touch(const TouchEvent& event, const Metrics& metrics, const UiState& state) {
    const Layout l = layout(metrics, state);
    Eased& scroll = top().scroll;
    switch (event.action) {
        case TouchAction::Down: {
            const bool coasting = scroll.moving();
            scroll.snap(scroll.value());
            velocity_ = 0;
            // Un doigt posé pendant l'élan l'arrête, sans rien toucher d'autre.
            pressed_ = coasting ? Target{} : hit(l, event.local);
            gesture_ = Gesture::Press;
            grab_ = event.local;
            break;
        }
        case TouchAction::Move:
            if (gesture_ == Gesture::Press &&
                length(event.local - grab_) > kDragSlop * metrics.density) {
                beginDrag(l, event.local);
            }
            if (gesture_ == Gesture::Scroll) {
                scroll.snap(clampSafe(grabScroll_ + grab_.y - event.local.y, 0, l.maxScroll));
            } else if (gesture_ == Gesture::Slide) {
                slide(l, pressed_, event.local.x, state, false);
            }
            break;

        case TouchAction::Up:
        case TouchAction::Cancel: {
            const Gesture gesture = gesture_;
            const Target target = pressed_;
            const bool lifted = event.action == TouchAction::Up;
            gesture_ = Gesture::None;
            pressed_ = {};
            if (gesture == Gesture::Slide) {
                if (lifted) {
                    slide(l, target, event.local.x, state, true);
                } else {
                    edit(state, [](Config&) {}, true);  // La dernière valeur vue est la bonne.
                }
            } else if (gesture == Gesture::Scroll && lifted && state.animate) {
                scroll.to(clampSafe(scroll.value() + velocity_ / kGlide, 0, l.maxScroll));
            } else if (gesture == Gesture::Press && lifted && hit(l, event.local) == target) {
                tap(l, target, state);
            }
            break;
        }
    }
}

// Un glissement est un défilement, sauf s'il part à l'horizontale depuis un curseur glissant.
void Host::beginDrag(const Layout& l, Point p) {
    const Point delta = p - grab_;
    const bool sideways = std::fabs(delta.x) > std::fabs(delta.y);
    const std::size_t index = static_cast<std::size_t>(pressed_.row);
    const bool onSlider = pressed_.area == Target::Area::Row && index < l.rows.size() &&
                          l.rows[index].row.kind == Kind::Slider;
    if (onSlider && sideways) {
        gesture_ = Gesture::Slide;
        return;
    }
    gesture_ = Gesture::Scroll;
    pressed_ = {};
    armed_.clear();
    grab_ = p;  // Le contenu part d'où il est, sans sauter de la distance de déclenchement.
    grabScroll_ = lastScroll_ = top().scroll.value();
}

void Host::slide(const Layout& l, const Target& target, float x, const UiState& state,
                 bool final) {
    // La page peut avoir changé sous le doigt, par exemple si son curseur a disparu.
    const std::size_t index = static_cast<std::size_t>(target.row);
    if (index >= l.rows.size() || l.rows[index].row.kind != Kind::Slider) return;
    const PlacedRow& placed = l.rows[index];
    const Row& row = placed.row;
    const float t = clampSafe((x - placed.control.x) / placed.control.w, 0, 1);
    const float steps = t * static_cast<float>(row.range.max - row.range.min) /
                        static_cast<float>(row.range.step);
    const int value = row.range.min + row.range.step * static_cast<int>(std::lround(steps));
    if (!final && value == row.current) return;
    edit(state, [&](Config& next) { row.store(next, value); }, final);
}

void Host::tap(const Layout& l, const Target& target, const UiState& state) {
    if (target.area != Target::Area::Row) armed_.clear();
    switch (target.area) {
        case Target::Area::Outside:
        case Target::Area::Close: close(); break;
        case Target::Area::Back: pop(); break;
        case Target::Area::Body: top().page->body()->tap(target.zone, state); break;
        case Target::Area::Row: tapRow(l, target, state); break;
        case Target::Area::Card:
        case Target::Area::None: break;
    }
}

void Host::tapRow(const Layout& l, const Target& target, const UiState& state) {
    const Row& row = l.rows[static_cast<std::size_t>(target.row)].row;
    const bool confirmed = armed_ == row.label;
    armed_.clear();
    const auto store = [&](int value) {
        edit(state, [&](Config& next) { row.store(next, value); }, true);
    };
    switch (row.kind) {
        case Kind::Link: row.action(); break;
        case Kind::Button:
            if (row.confirm.empty() || confirmed) {
                row.action();
            } else {
                armed_ = row.label;
            }
            break;
        case Kind::Switch: store(row.current == 0 ? 1 : 0); break;
        case Kind::Choice:
        case Kind::Palette: store(target.zone); break;
        case Kind::Slider: slide(l, target, grab_.x, state, true); break;
        case Kind::Section:
        case Kind::Note:
        case Kind::Preview: break;
    }
}

// --- Dessin -----------------------------------------------------------------------------------

bool Host::draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt) {
    bool moving = coast(dt, state);
    Layout l = layout(metrics, state);
    const Painter p{canvas, text_, l.u, l.su};

    canvas.clear(Color{0, 0, 0, 0.62f});
    canvas.roundRect(l.card, theme::kRadiusXl * l.u, theme::kSurface);
    if (Body* body = top().page->body()) {
        const bool pressed = pressed_.area == Target::Area::Body;
        body->draw(p, l.body, pressed ? pressed_.zone : Body::kNoZone, state);
    } else {
        moving = drawRows(canvas, l, state, dt) || moving;
    }
    drawHeader(p, l, state);
    canvas.roundRectOutline(l.card, theme::kRadiusXl * l.u, hairline(l.u), theme::kLineStrong);
    return moving;
}

// Avance l'élan du défilement, et mesure la vitesse du doigt pour le suivant.
bool Host::coast(float dt, const UiState& state) {
    Eased& scroll = top().scroll;
    if (!state.animate) {
        scroll.snap(scroll.target());
        return false;
    }
    if (gesture_ != Gesture::Scroll) {
        scroll.step(dt, 0.5f);
        return scroll.moving();
    }
    if (dt <= 0) return false;
    const float now = (scroll.value() - lastScroll_) / dt;
    lastScroll_ = scroll.value();
    velocity_ += (now - velocity_) * (1 - std::exp(-dt * 25));
    // Un doigt immobile perd son élan : encore quelques images, puis plus rien à redessiner.
    if (std::fabs(velocity_) < kSlowest) velocity_ = 0;
    return velocity_ != 0;
}

void Host::drawHeader(const Painter& p, const Layout& l, const UiState& state) {
    const float u = l.u;
    float x = l.card.x + kPadding * u;
    const float middle = l.header.center().y;
    if (l.back.w > 0) {
        icons::chevron(p.canvas, {x + 4 * u, middle}, u, -1,
                       pressed_.area == Target::Area::Back ? theme::kText : theme::kTextDim);
        x += 20 * u;
    }
    p.label(top().page->title(state), theme::strong(16 * l.su),
            {x, l.header.y, l.close.x - x, l.header.h}, theme::kText);
    icons::cross(p.canvas, l.close.center(), u,
                 pressed_.area == Target::Area::Close ? theme::kText : theme::kTextDim);
    const float line = hairline(u);
    p.divider(l.card.x + line, l.header.bottom() - line, l.card.w - 2 * line);
}

// L'interrupteur glisse vers sa position ; la première fois, il y est déjà.
const Eased& Host::stepSwitch(const Row& row, const UiState& state, float dt) {
    const float target = static_cast<float>(row.current);
    Eased& on = top().switches.try_emplace(row.label, target, 16.f).first->second;
    on.to(target);
    if (state.animate) {
        on.step(dt);
    } else {
        on.snap(target);
    }
    return on;
}

bool Host::drawRows(Canvas& canvas, Layout& l, const UiState& state, float dt) {
    const Rect view = l.viewport;
    const int width = static_cast<int>(view.w);
    const int height = static_cast<int>(view.h);
    if (width <= 0 || height <= 0) return false;
    if (rows_.width() != width || rows_.height() != height) rows_.resize(width, height);
    Canvas layer = rows_.canvas();
    layer.clear(theme::kSurface);
    const Painter p{layer, text_, l.u, l.su};

    bool moving = false;
    for (std::size_t i = 0; i < l.rows.size(); ++i) {
        PlacedRow& placed = l.rows[i];
        if (placed.rect.bottom() <= view.y || placed.rect.y >= view.bottom()) continue;
        placed.shift({-view.x, -view.y});
        RowLook look;
        if (pressed_.area == Target::Area::Row && pressed_.row == static_cast<int>(i)) {
            look.pressed = pressed_.zone;
        }
        look.armed = !armed_.empty() && armed_ == placed.row.label;
        if (placed.row.kind == Kind::Switch) {
            const Eased& on = stepSwitch(placed.row, state, dt);
            look.on = on.value();
            moving = on.moving() || moving;
        }
        drawRow(p, placed, look);
    }

    // Un fondu en bas et une réglette à droite disent qu'il y a autre chose à voir.
    const float scroll = std::round(top().scroll.value());
    const float fade = std::min(22 * l.u, l.maxScroll - scroll);
    for (float y = 0; y < fade; ++y) {
        layer.roundRect({0, view.h - 1 - y, view.w, 1}, 0,
                        theme::kSurface.fade(fade / (22 * l.u) * (1 - y / fade)));
    }
    if (l.maxScroll > 0) {
        const float shown = view.h / (view.h + l.maxScroll);
        const Rect rail{view.w - 3 * l.u, 4 * l.u, 2 * l.u, view.h - 8 * l.u};
        layer.roundRect({rail.x, rail.y + rail.h * (1 - shown) * scroll / l.maxScroll, rail.w,
                         rail.h * shown},
                        l.u, theme::kLineStrong);
    }
    canvas.copy(rows_, static_cast<int>(view.x), static_cast<int>(view.y));
    return moving;
}

}  // namespace helix::menu
