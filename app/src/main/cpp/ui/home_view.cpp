#include "ui/home_view.h"

#include <sstream>

#include "ui/icons.h"
#include "ui/logo.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kGutter = 20;
constexpr float kMaxContent = 480;
constexpr float kUpdateRow = 56;
constexpr float kUpdateButton = 36;
constexpr float kCardPadding = 16;
constexpr float kButtonHeight = 50;
constexpr float kHelpHeight = 44;
constexpr float kBar = 56;
constexpr float kGap = 12;  // Entre l'en-tête, les cartes et la barre.
// En largeur, le panneau flottant est rangé à droite : les cartes lui laissent la place.
constexpr float kPanelRoom = 74;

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

// --- Mise en page -----------------------------------------------------------------------------

HomeView::Layout HomeView::withScale(const Metrics& metrics, float shrink) const {
    Layout l;
    l.u = metrics.density * shrink;
    l.su = l.u * std::min(metrics.fontScale, 1.5f);
    return l;
}

// Paysage, tablette, pliable ouvert : le texte à gauche, l'image ou les cartes à droite.
bool HomeView::isWide(Size size, float u) { return size.w > size.h * 1.1f && size.w >= 560 * u; }

float HomeView::placeHeader(Layout& l, const Metrics& metrics, float left, float right) {
    l.logo = {left, insets_.top + 14 * l.u, 26 * l.u, 30 * l.u};
    const float groupW = (2 * (kOptionWidth + kOptionInset) + kOptionGap) * l.u;
    const float groupH = (kOptionHeight + 2 * kOptionInset) * l.u;
    l.languages = {right - groupW, l.logo.center().y - groupH / 2, groupW, groupH};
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
    return l.logo.bottom() + 10 * l.u;
}

float HomeView::placeHeadline(Layout& l, const UiState& state, float size, float top,
                              float width) {
    TextStyle style = theme::display(size * l.su);
    l.headline = text_.wrap(state.strings(messageFor(state, helping_).headline), style, width);
    // Un mot plus large que la colonne ne se coupe pas : le titre se réduit.
    for (const std::string& line : l.headline) style = scaledTo(width, line, style);
    l.headlineSize = style.size;
    l.headlineTop = top;
    return static_cast<float>(l.headline.size()) * kHeadlineLeading * l.headlineSize;
}

float HomeView::placeLead(Layout& l, const UiState& state, float width) {
    const TextStyle style = theme::body(kLead * l.su);
    std::istringstream paragraphs(state.strings(messageFor(state, helping_).lead));
    for (std::string paragraph; std::getline(paragraphs, paragraph);) {
        const auto lines = text_.wrap(paragraph, style, width);
        l.lead.insert(l.lead.end(), lines.begin(), lines.end());
    }
    return static_cast<float>(l.lead.size()) * kLeadLeading * l.su;
}

float HomeView::updateHeight(const Layout& l, const UiState& state) const {
    const bool offered =
        state.update && state.update->stage() != UpdateFlow::Stage::None && !announce_.open();
    return offered ? std::max(kUpdateRow * l.u, 40 * l.su) : 0;
}

HomeView::Layout HomeView::layoutLocked(const Metrics& metrics, const UiState& state, float shrink,
                                        bool withLead) {
    Layout l = withScale(metrics, shrink);
    const float w = metrics.size.w;
    const float h = metrics.size.h;
    const float padL = std::max(kGutter * l.u, insets_.left + 12 * l.u);
    const float padR = std::max(kGutter * l.u, insets_.right + 12 * l.u);
    const bool wide = isWide(metrics.size, l.u);
    const float room = w - padL - padR;
    const float columnW =
        wide ? clampSafe(room * 0.5f, 300 * l.u, 440 * l.u) : std::min(room, kMaxContent * l.u);
    const float columnX = wide ? padL : padL + (room - columnW) / 2;
    const float headerBottom =
        placeHeader(l, metrics, columnX, wide ? w - padR : columnX + columnW);

    const float headlineH = placeHeadline(l, state, kHeadline, 0, columnW);
    const float leadH = withLead ? 10 * l.u + placeLead(l, state, columnW) : 0;
    const float buttonH = std::max(kButtonHeight * l.u, 34 * l.su);
    const float updateH = updateHeight(l, state);
    const float updateGap = updateH > 0 ? kGap * l.u : 0;
    const float helpH = state.mayBlockAccess ? std::max(kHelpHeight * l.u, 34 * l.su) : 0;
    const float blockH = headlineH + leadH + 22 * l.u + updateH + updateGap + buttonH + helpH;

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
    const float buttonW = wide ? std::min(columnW, 260 * l.u) : columnW;
    l.updateRow = {columnX, actionTop, buttonW, updateH};
    l.authorize = {columnX, actionTop + updateH + updateGap, buttonW, buttonH};
    l.help = {columnX, l.authorize.bottom(), buttonW, helpH};
    return l;
}

HomeView::Layout HomeView::layoutTools(const Metrics& metrics, const UiState& state, float shrink,
                                       int words) {
    Layout l = withScale(metrics, shrink);
    const float u = l.u;
    const float w = metrics.size.w;
    const float padL = std::max(kGutter * u, insets_.left + 12 * u);
    const float padR = std::max(kGutter * u, insets_.right + 12 * u);
    const float bottom = metrics.size.h - insets_.bottom - kGutter * u;
    const float room = w - padL - padR;
    const bool wide = isWide(metrics.size, u);
    // En hauteur, une seule colonne ; en largeur, les cartes passent à droite du reste.
    const float columnW =
        wide ? clampSafe(room * 0.36f, 230 * u, 360 * u) : std::min(room, kMaxContent * u);
    const float columnX = wide ? padL : padL + (room - columnW) / 2;

    // En hauteur, les cartes disent tout. À côté d'elles, en largeur, il reste de la place.
    float y = placeHeader(l, metrics, columnX, columnX + columnW) + 10 * u;
    if (words > 0 && wide) y += placeHeadline(l, state, kHeadline, y, columnW) + kGap * u;
    if (words > 1 && wide) {
        l.leadTop = y - 2 * u;
        y += placeLead(l, state, columnW) + kGap * u;
    }
    if (const float updateH = updateHeight(l, state); updateH > 0) {
        l.updateRow = {columnX, y, columnW, updateH};
        y += updateH + kGap * u;
    }

    const float barH = std::max(kBar * u, 34 * l.su);
    l.gear = {columnX + columnW - barH, bottom - barH, barH, barH};
    l.bar = {columnX, l.gear.y, l.gear.x - 8 * u - columnX, barH};
    l.switchTrack = switchTrack(l.bar.right() - kCardPadding * u, l.bar.center().y, u);

    Rect cards{columnX, y, columnW, l.bar.y - kGap * u - y};
    if (wide) {
        const float left = columnX + columnW + 28 * u;
        cards = {left, l.logo.y, w - padR - kPanelRoom * u - left, bottom - l.logo.y};
    }
    l.tools = ToolGrid::place(cards, u, wide);
    l.fits = l.tools.fits && y <= l.bar.y;
    return l;
}

HomeView::Layout HomeView::layout(const Metrics& metrics, const UiState& state) {
    // Petite fenêtre (écran partagé, vieux téléphone) : on retire l'explication, puis on
    // réduit l'ensemble, plutôt que de couper les commandes.
    if (state.serviceReady) {
        Layout l = layoutTools(metrics, state, 1, 2);
        for (int words = 1; words >= 0 && !l.fits; --words) {
            l = layoutTools(metrics, state, 1, words);
        }
        for (float shrink = 0.92f; !l.fits && shrink > 0.45f; shrink -= 0.08f) {
            l = layoutTools(metrics, state, shrink, 0);
        }
        return l;
    }
    Layout l = layoutLocked(metrics, state, 1, true);
    // Comment débloquer l'accès se garde plus longtemps, tant que cela reste lisible.
    for (float shrink = 0.92f; helping_ && !l.fits && shrink > 0.6f; shrink -= 0.08f) {
        l = layoutLocked(metrics, state, shrink, true);
    }
    for (float shrink = 1; !l.fits && shrink > 0.45f; shrink -= 0.08f) {
        l = layoutLocked(metrics, state, shrink, false);
    }
    return l;
}

// --- Dessin -----------------------------------------------------------------------------------

bool HomeView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt) {
    switch_.to(state.config.overlayVisible ? 1.f : 0.f);
    language_.to(state.config.language == Language::English ? 1.f : 0.f);
    if (first_ || !state.animate) {
        switch_.snap(switch_.target());
        language_.snap(language_.target());
        first_ = false;
    } else {
        switch_.step(dt);
        language_.step(dt);
    }

    if (state.serviceReady) helping_ = false;
    const bool announced = announce_.follow(state);
    const Layout l = layout(metrics, state);
    const Painter p{canvas, text_, l.u, l.su};
    canvas.clear(theme::kBackground);

    if (l.hero.w > 72 * l.u) drawHero(canvas, l);
    // Comme dans le panneau : rouge tant qu'on filme, orange en pause.
    drawLogo(canvas, l.logo, state.recorder.paused() ? theme::kAmber : theme::kRed,
             state.recorder.filming() ? 1.f : 0.f);
    if (l.titleSize > 0) {
        text_.draw(canvas, kAppName, theme::strong(l.titleSize), l.title, theme::kText);
    }
    drawLanguages(canvas, l);
    drawWords(canvas, l, state);

    bool moving = switch_.moving() || language_.moving();
    if (state.serviceReady) {
        moving = grid_.draw(p, l.tools, pressed_.tool, heldFor_ / kHoldSeconds, state, dt) || moving;
        drawBar(p, l, state);
    } else {
        drawAuthorize(canvas, l, state.strings);
        if (l.help.h > 0) drawHelp(canvas, l, state.strings);
    }
    if (l.updateRow.h > 0) {
        moving = progress_.step(*state.update, dt, state.animate) || moving;
        drawUpdate(p, l, state);
    }
    if (announced) moving = announce_.draw(canvas, metrics, insets_, state, dt) || moving;
    if (!pressed_.tool) return moving;

    heldFor_ += dt;
    if (heldFor_ >= kHoldSeconds) {
        const Tool tool = *pressed_.tool;
        pressed_ = {};  // Le doigt qui se lèvera ne doit plus rien basculer.
        actions_.openToolMenu(tool);  // En dernier : peut modifier ce que `state` désigne.
    }
    return true;
}

void HomeView::drawWords(Canvas& canvas, const Layout& l, const UiState& state) {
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
        const Color idle = pressed_.button == button ? theme::kText : theme::kTextDim;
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
    drawHeroAccent(canvas, l.hero, 0, 0, l.u);  // Éteint : Helix attend son accès.
}

void HomeView::drawAuthorize(Canvas& canvas, const Layout& l, const Strings& strings) {
    canvas.roundRect(l.authorize, theme::kRadiusLg * l.u,
                     pressed_.button == Button::Authorize ? theme::kBlueLow : theme::kBlue);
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
               pressed_.button == Button::Help ? theme::kText : theme::kBlueHigh, Align::Center);
}

void HomeView::drawBar(const Painter& p, const Layout& l, const UiState& state) {
    const float u = l.u;
    const bool pushed = pressed_.button == Button::Toggle;
    p.framed(l.bar, theme::kRadiusLg, pushed ? theme::kSurface2 : theme::kSurface);
    const float left = l.bar.x + kCardPadding * u;
    p.label(state.strings(Text::ShowPanel), theme::body(15 * l.su),
            {left, l.bar.y, l.switchTrack.x - kGap * u - left, l.bar.h}, theme::kText);
    p.toggle(l.switchTrack, switch_.value());

    const bool pressed = pressed_.button == Button::Settings;
    p.framed(l.gear, theme::kRadiusLg, pressed ? theme::kSurface3 : theme::kSurface);
    icons::gear(p.canvas, l.gear.center(), 1.1f * u, pressed ? theme::kText : theme::kTextDim);
}

void HomeView::drawUpdate(const Painter& p, const Layout& l, const UiState& state) {
    const UpdateFlow& update = *state.update;
    const Strings& strings = state.strings;
    const float u = l.u;
    p.framed(l.updateRow, theme::kRadiusLg, theme::kSurface);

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
              pressed_.button == Button::Update);
    if (both) p.label(version, style, {row.x, row.y, left, row.h}, theme::kText);
}

TextStyle HomeView::scaledTo(float maxWidth, const std::string& utf8, TextStyle style) {
    const float width = text_.mask(utf8, style).advance;
    if (width > maxWidth) style.size *= std::max(0.f, maxWidth) / width;
    return style;
}

// --- Toucher ----------------------------------------------------------------------------------

HomeView::Target HomeView::hit(Point p, const Layout& l) const {
    if (l.updateRow.contains(p)) return {Button::Update};
    if (l.authorize.contains(p)) return {Button::Authorize};
    if (l.help.contains(p)) return {Button::Help};
    if (l.gear.contains(p)) return {Button::Settings};
    if (l.bar.contains(p)) return {Button::Toggle};
    if (const std::optional<Tool> tool = ToolGrid::hit(l.tools, p)) return {Button::Card, tool};
    if (l.languagesTouch.contains(p)) {
        return {p.x < l.languages.center().x ? Button::French : Button::English};
    }
    return {};
}

void HomeView::touch(const TouchEvent& event, const Metrics& metrics, const UiState& state) {
    if (announce_.follow(state)) {
        pressed_ = {};  // Rien ne passe au travers de l'annonce.
        announce_.touch(event, metrics, insets_, state);
        return;
    }
    const Target under = hit(event.local, layout(metrics, state));
    switch (event.action) {
        case TouchAction::Down:
            pressed_ = under;
            heldFor_ = 0;
            break;
        case TouchAction::Move:
            if (under != pressed_) pressed_ = {};
            break;
        case TouchAction::Cancel: pressed_ = {}; break;
        case TouchAction::Up: {
            const Target target = pressed_;
            pressed_ = {};
            if (target == under) act(target, state);
            break;
        }
    }
}

void HomeView::act(const Target& target, const UiState& state) {
    const auto choose = [&](Language language) {
        if (language == state.config.language) return;
        Config config = state.config;
        config.language = language;
        actions_.applyConfig(config, true);
    };
    switch (target.button) {
        case Button::Update:
            if (!UpdateProgress::visible(*state.update)) actions_.installUpdate();
            break;
        case Button::Card: {
            const Tool tool = *target.tool;
            // Sur un Android trop ancien, il n'y a rien à allumer : la page dit pourquoi.
            if (!ToolGrid::supports(state, tool)) {
                actions_.openToolMenu(tool);
                break;
            }
            Config config = state.config;
            config.tools[tool] = !config.tools[tool];
            actions_.applyConfig(config, true);
            break;
        }
        case Button::Toggle: actions_.toggleOverlay(); break;
        case Button::Settings: actions_.openMenu(); break;
        case Button::Authorize:
            if (helping_) actions_.openAppInfo(); else actions_.openServiceSettings();
            break;
        case Button::Help: helping_ = !helping_; break;
        case Button::French: choose(Language::French); break;
        case Button::English: choose(Language::English); break;
        case Button::None: break;
    }
}

}  // namespace helix
