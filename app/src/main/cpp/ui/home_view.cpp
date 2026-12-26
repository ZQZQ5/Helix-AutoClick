#include "ui/home_view.h"

#include <sstream>

#include "ui/icons.h"
#include "ui/logo.h"
#include "ui/painter.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kGutter = 20;
constexpr float kMaxContent = 480;
constexpr float kCardHeader = 44;
constexpr float kUpdateRow = 56;
constexpr float kUpdateButton = 36;
constexpr float kToggleRow = 56;
constexpr float kIntervalRow = 62;
constexpr float kCardPadding = 16;
constexpr float kButtonHeight = 50;
constexpr float kHelpHeight = 44;
constexpr float kGearButton = 40;

// Le choix de langue, aux cotes du site.
constexpr float kOptionWidth = 36;
constexpr float kOptionHeight = 30;
constexpr float kOptionGap = 2;
constexpr float kOptionInset = 4;  // Bordure comprise.
constexpr float kOptionRadius = 6;
constexpr float kMinTouch = 44;

constexpr char kAppName[] = "Helix";

// Tailles et interlignes du texte.
constexpr float kTitle = 18;
constexpr float kHeadline = 36;
constexpr float kHeadlineLeading = 39.f / 36;  // En fraction de la taille.
constexpr float kLead = 15.5f;
constexpr float kLeadLeading = 24;
// Descend la ligne de base pour centrer les capitales sur un axe, en fraction de la taille.
constexpr float kCapsDrop = 0.36f;

struct Message {
    Text headline;
    Text accent;  // Le mot en bleu, comme dans les titres du site.
    Text lead;
};

constexpr Message kUnauthorized{Text::UnauthorizedTitle, Text::UnauthorizedAccent,
                                Text::UnauthorizedLead};
constexpr Message kBlocked{Text::BlockedTitle, Text::BlockedAccent, Text::BlockedLead};
constexpr Message kHidden{Text::HiddenTitle, Text::HiddenAccent, Text::HiddenLead};
constexpr Message kReady{Text::ReadyTitle, Text::ReadyAccent, Text::ReadyLead};
constexpr Message kRunning{Text::RunningTitle, Text::RunningAccent, Text::RunningLead};

const Message& messageFor(const UiState& state, bool helping) {
    if (!state.serviceReady) return helping ? kBlocked : kUnauthorized;
    if (state.running) return kRunning;
    return state.config.overlayVisible ? kReady : kHidden;
}

}  // namespace

HomeView::Layout HomeView::layoutAt(const Metrics& metrics, const UiState& state, float shrink,
                                    bool withLead) {
    Layout l;
    l.u = metrics.density * shrink;
    l.su = l.u * std::min(metrics.fontScale, 1.5f);
    const float w = metrics.size.w;
    const float h = metrics.size.h;
    const float padL = std::max(kGutter * l.u, insets_.left + 12 * l.u);
    const float padR = std::max(kGutter * l.u, insets_.right + 12 * l.u);
    // Paysage, tablette, pliable ouvert : le texte à gauche, le grand logo à droite.
    const bool wide = w > h * 1.1f && w >= 560 * l.u;

    const float room = w - padL - padR;
    const float columnW =
        wide ? clampSafe(room * 0.5f, 300 * l.u, 440 * l.u) : std::min(room, kMaxContent * l.u);
    const float columnX = wide ? padL : padL + (room - columnW) / 2;

    const float headerTop = insets_.top + 14 * l.u;
    l.logo = {columnX, headerTop, 26 * l.u, 30 * l.u};
    const float groupW = (2 * (kOptionWidth + kOptionInset) + kOptionGap) * l.u;
    const float groupH = (kOptionHeight + 2 * kOptionInset) * l.u;
    const float headerRight = wide ? w - padR : columnX + columnW;
    l.languages = {headerRight - groupW, l.logo.center().y - groupH / 2, groupW, groupH};
    // La cible du doigt garde sa taille quand la mise en page se réduit.
    l.languagesTouch = Rect::around(l.languages.center(),
                                    std::max(groupW + 8 * l.u, 2 * kMinTouch * metrics.density),
                                    std::max(groupH, kMinTouch * metrics.density));
    const float titleX = l.logo.right() + 13 * l.u;
    const float titleSize =
        scaledTo(l.languages.x - 12 * l.u - titleX, kAppName, theme::strong(kTitle * l.su)).size;
    // Trop réduit, le nom ne se lit plus : le logo suffit.
    l.titleSize = titleSize >= 0.7f * kTitle * l.u ? titleSize : 0;
    l.title = {titleX, l.logo.center().y + kCapsDrop * titleSize};
    const float headerBottom = l.logo.bottom() + 10 * l.u;

    TextStyle headline = theme::display(kHeadline * l.su);
    const Message& message = messageFor(state, helping_);
    l.headline = text_.wrap(state.strings(message.headline), headline, columnW);
    // Un mot plus large que la colonne ne se coupe pas : le titre se réduit.
    for (const std::string& line : l.headline) headline = scaledTo(columnW, line, headline);
    l.headlineSize = headline.size;
    std::size_t leadLines = 0;
    if (withLead) {
        const TextStyle style = theme::body(kLead * l.su);
        std::istringstream paragraphs(state.strings(message.lead));
        for (std::string paragraph; std::getline(paragraphs, paragraph);) {
            const auto lines = text_.wrap(paragraph, style, columnW);
            l.lead.insert(l.lead.end(), lines.begin(), lines.end());
        }
        leadLines = l.lead.size();
        // La place du plus long message est réservée : rien ne saute en changeant d'état.
        if (state.serviceReady) {
            for (const Message* m : {&kHidden, &kReady, &kRunning}) {
                const auto lines = text_.wrap(state.strings(m->lead), style, columnW);
                leadLines = std::max(leadLines, lines.size());
            }
        }
    }

    const float headerH = std::max(kCardHeader * l.u, 30 * l.su);
    const float toggleH = std::max(kToggleRow * l.u, 34 * l.su);
    const float intervalH = std::max(kIntervalRow * l.u, 34 * l.su);
    const float headlineH =
        static_cast<float>(l.headline.size()) * kHeadlineLeading * l.headlineSize;
    const float leadH =
        withLead ? 10 * l.u + static_cast<float>(leadLines) * kLeadLeading * l.su : 0;
    const float actionH = state.serviceReady ? headerH + toggleH + intervalH
                                             : std::max(kButtonHeight * l.u, 34 * l.su);
    // Une version à installer : en haut de la carte, ou dans la sienne au-dessus du bouton.
    const bool offered =
        state.update && state.update->stage() != UpdateFlow::Stage::None && !announce_.open();
    const float updateH = offered ? std::max(kUpdateRow * l.u, 40 * l.su) : 0;
    const float updateGap = offered && !state.serviceReady ? 12 * l.u : 0;
    const float helpH = !state.serviceReady && state.mayBlockAccess
                            ? std::max(kHelpHeight * l.u, 34 * l.su)
                            : 0;
    const float blockH = headlineH + leadH + 22 * l.u + updateH + updateGap + actionH + helpH;

    const float bottom = h - insets_.bottom - kGutter * l.u;
    l.fits = blockH <= bottom - headerBottom;
    // En portrait le bloc est en bas, à portée du pouce ; à côté du logo il est centré.
    l.headlineTop = wide ? headerBottom + std::max(0.f, (bottom - headerBottom - blockH) / 2)
                         : std::max(headerBottom, bottom - blockH);
    l.leadTop = l.headlineTop + headlineH + 10 * l.u;
    const float actionTop = l.headlineTop + headlineH + leadH + 22 * l.u;

    if (wide) {
        const float left = columnX + columnW;
        const float side = std::min((w - left) * 0.86f, h * 0.74f);
        l.hero = Rect::around({(left + w - insets_.right) / 2, h / 2}, side, side);
    } else {
        const float space = l.headlineTop - headerBottom;
        const float side = std::min(w * 0.82f, space * 0.9f);
        l.hero = Rect::around({w / 2, headerBottom + space * 0.48f}, side, side);
    }

    if (!state.serviceReady) {
        const float buttonW = wide ? std::min(columnW, 260 * l.u) : columnW;
        l.updateRow = {columnX, actionTop, buttonW, updateH};
        l.authorize = {columnX, actionTop + updateH + updateGap, buttonW, actionH};
        l.help = {columnX, l.authorize.bottom(), buttonW, helpH};
        return l;
    }
    l.updateRow = {columnX, actionTop, columnW, updateH};
    l.card = {columnX, actionTop, columnW, updateH + actionH};
    l.cardHeader = {columnX, l.updateRow.bottom(), columnW, headerH};
    l.toggleRow = {columnX, l.cardHeader.bottom(), columnW, toggleH};
    l.intervalRow = {columnX, l.toggleRow.bottom(), columnW, intervalH};
    const float right = l.card.right() - kCardPadding * l.u;
    l.switchTrack = switchTrack(right, l.toggleRow.center().y, l.u);
    const float side = kGearButton * l.u;
    l.gear = {right - side, l.intervalRow.center().y - side / 2, side, side};
    return l;
}

HomeView::Layout HomeView::layout(const Metrics& metrics, const UiState& state) {
    Layout l = layoutAt(metrics, state, 1, true);
    // Petite fenêtre (écran partagé, vieux téléphone) : on retire l'explication, puis on
    // réduit l'ensemble, plutôt que de couper les commandes.
    // Comment débloquer l'accès se garde plus longtemps, tant que cela reste lisible.
    for (float shrink = 0.92f; helping_ && !l.fits && shrink > 0.6f; shrink -= 0.08f) {
        l = layoutAt(metrics, state, shrink, true);
    }
    for (float shrink = 1; !l.fits && shrink > 0.45f; shrink -= 0.08f) {
        l = layoutAt(metrics, state, shrink, false);
    }
    return l;
}

HomeView::Button HomeView::hit(Point p, const Layout& l) const {
    if (l.updateRow.contains(p)) return Button::Update;
    if (l.authorize.contains(p)) return Button::Authorize;
    if (l.help.contains(p)) return Button::Help;
    if (l.intervalRow.contains(p)) return Button::Interval;
    if (l.toggleRow.contains(p)) return Button::Toggle;
    if (l.languagesTouch.contains(p)) {
        return p.x < l.languages.center().x ? Button::French : Button::English;
    }
    return Button::None;
}

bool HomeView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt) {
    const bool shown = state.serviceReady && state.config.overlayVisible;
    lit_.to(shown ? 1.f : 0.f);
    switch_.to(shown ? 1.f : 0.f);
    active_.to(state.running ? 1.f : 0.f);
    language_.to(state.config.language == Language::English ? 1.f : 0.f);
    if (first_ || !state.animate) {
        lit_.snap(lit_.target());
        switch_.snap(switch_.target());
        active_.snap(active_.target());
        language_.snap(language_.target());
        first_ = false;
    } else {
        lit_.step(dt);
        switch_.step(dt);
        active_.step(dt);
        language_.step(dt);
    }

    if (state.serviceReady) helping_ = false;
    const bool announced = announce_.follow(state);
    const Layout l = layout(metrics, state);
    canvas.clear(theme::kBackground);

    if (l.hero.w > 72 * l.u) drawHero(canvas, l);
    drawLogo(canvas, l.logo);
    if (l.titleSize > 0) {
        text_.draw(canvas, kAppName, theme::strong(l.titleSize), l.title, theme::kText);
    }
    drawLanguages(canvas, l);

    const Message& message = messageFor(state, helping_);
    float y = l.headlineTop;
    for (const std::string& line : l.headline) {
        text_.drawAccented(canvas, line, state.strings(message.accent),
                           theme::display(l.headlineSize),
                           {l.logo.x - 1.5f * l.u, y + 0.86f * l.headlineSize}, theme::kText,
                           theme::kBlueHigh);
        y += kHeadlineLeading * l.headlineSize;
    }
    y = l.leadTop;
    for (const std::string& line : l.lead) {
        text_.draw(canvas, line, theme::body(kLead * l.su), {l.logo.x, y + 17 * l.su},
                   theme::kTextDim);
        y += kLeadLeading * l.su;
    }

    if (state.serviceReady) {
        drawCard(canvas, l, state);
    } else {
        drawAuthorize(canvas, l, state.strings);
        if (l.help.h > 0) drawHelp(canvas, l, state.strings);
    }
    bool moving = lit_.moving() || switch_.moving() || active_.moving() || language_.moving();
    if (l.updateRow.h > 0) {
        moving = progress_.step(*state.update, dt, state.animate) || moving;
        drawUpdate({canvas, text_, l.u, l.su}, l, state);
    }
    if (announced) moving = announce_.draw(canvas, metrics, insets_, state, dt) || moving;
    return moving;
}

void HomeView::drawLanguages(Canvas& canvas, const Layout& l) {
    const Rect& group = l.languages;
    Painter{canvas, text_, l.u, l.su}.framed(group, theme::kRadiusMd, theme::kSurface);

    const float english = language_.value();
    const float step = (kOptionWidth + kOptionGap) * l.u;
    const Rect french{group.x + kOptionInset * l.u, group.y + kOptionInset * l.u,
                      kOptionWidth * l.u, kOptionHeight * l.u};
    canvas.roundRect({french.x + step * english, french.y, french.w, french.h},
                     kOptionRadius * l.u, theme::kBlue);

    const TextStyle style = theme::tag(11.5f * std::min(l.su, 1.3f * l.u));
    const auto option = [&](const char* code, float x, float active, Button button) {
        const Color idle = pressed_ == button ? theme::kText : theme::kTextDim;
        text_.draw(canvas, code, style, {x, french.center().y + kCapsDrop * style.size},
                   mix(idle, theme::kWhite, active), Align::Center);
    };
    option("FR", french.center().x, 1 - english, Button::French);
    option("EN", french.center().x + step, english, Button::English);
}

void HomeView::drawHero(Canvas& canvas, const Layout& l) {
    const Point c = l.hero.center();
    const Rect grid = Rect::around(c, l.hero.w * 1.7f, l.hero.w * 1.3f);
    const float glow = l.hero.w * 0.72f;
    // Zone touchée par le halo et la grille, à bords entiers, limitée à l'écran.
    const int x0 = std::max(0, static_cast<int>(std::floor(grid.x)));
    const int y0 = std::max(0, static_cast<int>(std::floor(c.y - glow)));
    const int x1 = std::min(canvas.width(), static_cast<int>(std::ceil(grid.right())));
    const int y1 = std::min(canvas.height(), static_cast<int>(std::ceil(c.y + glow)));
    if (x1 <= x0 || y1 <= y0) return;

    const bool moved = l.hero.x != heroArea_.x || l.hero.y != heroArea_.y ||
                       l.hero.w != heroArea_.w || heroLayer_.width() != x1 - x0 ||
                       heroLayer_.height() != y1 - y0;
    if (moved) {
        heroArea_ = l.hero;
        heroLayer_.resize(x1 - x0, y1 - y0);
        Canvas layer = heroLayer_.canvas();
        const Point local{-static_cast<float>(x0), -static_cast<float>(y0)};
        layer.clear(theme::kBackground);
        layer.glow(c + local, glow, theme::kBlue.fade(0.13f));
        layer.dotGrid(shifted(grid, local), 14 * l.u, l.u, theme::kWhite.fade(0.06f));
        drawHeroBase(layer, shifted(l.hero, local), l.u);
    }
    canvas.copy(heroLayer_, x0, y0);
    drawHeroAccent(canvas, l.hero, lit_.value(), active_.value(), l.u);
}

void HomeView::drawAuthorize(Canvas& canvas, const Layout& l, const Strings& strings) {
    canvas.roundRect(l.authorize, theme::kRadiusLg * l.u,
                     pressed_ == Button::Authorize ? theme::kBlueLow : theme::kBlue);
    // Le libellé et sa flèche sont centrés ensemble, comme sur les boutons du site.
    const std::string label = strings(helping_ ? Text::OpenAppInfo : Text::OpenServiceSettings);
    const float gap = 11 * l.su;
    const float icon = 9 * l.su;
    const TextStyle style = scaledTo(l.authorize.w - 2 * kCardPadding * l.u - gap - icon, label,
                                     theme::strong(15.7f * l.su));
    const float labelW = text_.mask(label, style).advance;
    const Point c = l.authorize.center();
    const float x = c.x - (labelW + gap + icon) / 2;
    text_.draw(canvas, label, style, {x, c.y + kCapsDrop * style.size}, theme::kWhite);
    const Point tip{x + labelW + gap + icon, c.y - icon / 2};
    const float stroke = 1.6f * l.su;
    canvas.line({tip.x - icon, tip.y + icon}, tip, stroke, theme::kWhite);
    canvas.line({tip.x - icon * 0.78f, tip.y}, tip, stroke, theme::kWhite);
    canvas.line({tip.x, tip.y + icon * 0.78f}, tip, stroke, theme::kWhite);
}

void HomeView::drawHelp(Canvas& canvas, const Layout& l, const Strings& strings) {
    const std::string label = strings(helping_ ? Text::Back : Text::AccessDenied);
    const TextStyle style =
        scaledTo(l.help.w - 2 * kCardPadding * l.u, label, theme::strong(14.5f * l.su));
    const Point c = l.help.center();
    text_.draw(canvas, label, style, {c.x, c.y + kCapsDrop * style.size},
               pressed_ == Button::Help ? theme::kText : theme::kBlueHigh, Align::Center);
}

void HomeView::drawCard(Canvas& canvas, const Layout& l, const UiState& state) {
    const Painter p{canvas, text_, l.u, l.su};
    const float left = l.card.x + kCardPadding * l.u;
    const float right = l.card.right() - kCardPadding * l.u;
    const float radius = theme::kRadiusLg * l.u;

    canvas.roundRect(l.card, radius, theme::kSurface);
    if (pressed_ == Button::Toggle) canvas.roundRect(l.toggleRow, 0, theme::kSurface2);
    for (const Rect& row : {l.toggleRow, l.intervalRow}) p.divider(row.x, row.y, row.w);
    if (l.updateRow.h > 0) p.divider(l.cardHeader.x, l.cardHeader.y, l.cardHeader.w);
    canvas.roundRectOutline(l.card, radius, hairline(l.u), theme::kLineStrong);

    const Strings& strings = state.strings;
    const Timing& timing = state.config.timing;
    const float gap = 12 * l.u;
    const bool clicker = state.config.tools.clicker;
    // Un débit unique n'a de sens que si tous les curseurs suivent le rythme commun.
    const bool shared = state.config.sharedTimingOnly();
    const std::int64_t beat = std::max(timing.averageInterval(), timing.press.ms);
    drawPair(canvas, left, right, l.cardHeader.center().y, gap,
             {strings(Text::QuickSettings), theme::strong(14.5f * l.su), theme::kText},
             {clicker && shared ? strings.clickRate(beat) : std::string(), theme::tag(12 * l.su),
              mix(theme::kTextDim, theme::kBlueHigh, active_.value())});

    drawPair(canvas, left, l.switchTrack.x, l.toggleRow.center().y, gap,
             {strings(Text::ShowPanel), theme::body(15 * l.su), theme::kText}, {});
    p.toggle(l.switchTrack, switch_.value());

    const bool pressed = pressed_ == Button::Interval;
    p.framed(l.gear, theme::kRadiusMd, pressed ? theme::kSurface3 : theme::kSurface2);
    icons::gear(canvas, l.gear.center(), l.u, pressed ? theme::kText : theme::kTextDim);
    const Text label = !clicker ? Text::Settings : shared ? Text::Interval : Text::AllCursors;
    drawPair(canvas, left, l.gear.x - 14 * l.u, l.intervalRow.center().y, gap,
             {strings(label), theme::body(15 * l.su), theme::kText},
             {clicker ? strings.wait(timing.interval, timing.intervalSpread) : std::string(),
              theme::mono(14 * l.su), theme::kText});
}

void HomeView::drawUpdate(const Painter& p, const Layout& l, const UiState& state) {
    const UpdateFlow& update = *state.update;
    const Strings& strings = state.strings;
    const float u = l.u;
    if (!state.serviceReady) p.framed(l.updateRow, theme::kRadiusLg, theme::kSurface);

    const Rect row{l.updateRow.x + kCardPadding * u, l.updateRow.y,
                   l.updateRow.w - 2 * kCardPadding * u, l.updateRow.h};
    if (UpdateProgress::visible(update)) {
        progress_.draw(p, {row.x, row.y + 8 * u, row.w, row.h - 20 * u}, update, strings);
        return;
    }
    const bool failed = update.stage() == UpdateFlow::Stage::Failed;
    const std::string action = strings(failed ? Text::UpdateFailed : Text::UpdateNow);
    const std::string version = strings(Text::UpdateVersion, toString(update.release()->version));
    constexpr float kSize = 13.5f;
    const TextStyle style = theme::strong(14.5f * l.su);
    const float gap = 12 * u;
    float width = text_.mask(action, theme::strong(kSize * l.su)).advance + 28 * u;
    // Sans la place pour les deux, le bouton prend toute la ligne.
    const float left = row.w - gap - width;
    const bool both = left >= Painter::kSmallest * text_.mask(version, style).advance;
    if (!both) width = row.w;
    const float height = std::max(kUpdateButton * u, 28 * l.su);
    p.primary({row.right() - width, row.center().y - height / 2, width, height}, action, kSize,
              pressed_ == Button::Update);
    if (both) p.label(version, style, {row.x, row.y, left, row.h}, theme::kText);
}

TextStyle HomeView::scaledTo(float maxWidth, const std::string& utf8, TextStyle style) {
    const float width = text_.mask(utf8, style).advance;
    if (width > maxWidth) style.size *= std::max(0.f, maxWidth) / width;
    return style;
}

void HomeView::drawPair(Canvas& canvas, float left, float right, float axis, float gap,
                        const Cell& label, const Cell& value) {
    float wanted = text_.mask(label.text, label.style).advance;
    if (!value.text.empty()) wanted += text_.mask(value.text, value.style).advance;
    const float scale = std::min(1.f, std::max(0.f, right - left - gap) / wanted);
    const auto draw = [&](const Cell& cell, float x, Align align) {
        if (cell.text.empty()) return;
        TextStyle style = cell.style;
        style.size *= scale;
        text_.draw(canvas, cell.text, style, {x, axis + kCapsDrop * style.size}, cell.color, align);
    };
    draw(label, left, Align::Left);
    draw(value, right, Align::Right);
}

void HomeView::touch(const TouchEvent& event, const Metrics& metrics, const UiState& state) {
    if (announce_.follow(state)) {
        pressed_ = Button::None;  // Rien ne passe au travers de l'annonce.
        announce_.touch(event, metrics, insets_, state);
        return;
    }
    const auto choose = [&](Language language) {
        if (language == state.config.language) return;
        Config config = state.config;
        config.language = language;
        actions_.applyConfig(config, true);
    };
    const Button under = hit(event.local, layout(metrics, state));
    switch (event.action) {
        case TouchAction::Down: pressed_ = under; break;
        case TouchAction::Move:
            if (under != pressed_) pressed_ = Button::None;
            break;
        case TouchAction::Cancel: pressed_ = Button::None; break;
        case TouchAction::Up: {
            const Button button = pressed_;
            pressed_ = Button::None;
            if (button != under) break;
            switch (button) {
                case Button::Update:
                    if (!UpdateProgress::visible(*state.update)) actions_.installUpdate();
                    break;
                case Button::Toggle: actions_.toggleOverlay(); break;
                case Button::Interval:
                    if (state.config.tools.clicker) actions_.openClickerMenu();
                    else actions_.openMenu();
                    break;
                case Button::Authorize:
                    if (helping_) actions_.openAppInfo(); else actions_.openServiceSettings();
                    break;
                case Button::Help: helping_ = !helping_; break;
                case Button::French: choose(Language::French); break;
                case Button::English: choose(Language::English); break;
                case Button::None: break;
            }
            break;
        }
    }
}

}  // namespace helix
