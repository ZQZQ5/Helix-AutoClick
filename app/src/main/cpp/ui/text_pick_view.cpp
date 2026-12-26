#include "ui/text_pick_view.h"

#include <algorithm>
#include <utility>

#include "ui/theme.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kAround = 5;   // Du texte à son cadre.
constexpr float kReach = 22;   // Un doigt tombe rarement en plein sur un petit texte.
constexpr float kDim = 0.45f;  // Clarté de ce qui n'est pas du texte.

float distance(const Rect& r, Point p) {
    const float dx = std::max({r.x - p.x, 0.f, p.x - r.right()});
    const float dy = std::max({r.y - p.y, 0.f, p.y - r.bottom()});
    return length({dx, dy});
}

template <class Item, class BoxOf>
int nearest(const std::vector<Item>& items, Point p, float reach, BoxOf boxOf) {
    int best = -1;
    float least = reach;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const float d = distance(boxOf(items[i]), p);
        if (d < least) {
            least = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

}  // namespace

void TextPickView::open(Layer image) {
    dimmed_ = image;
    dimmed_.dim(kDim);
    image_ = std::move(image);
    lines_.clear();
    reading_ = true;
    line_ = part_ = -1;
    barOnTop_ = false;
    pressed_ = PickBar::Button::None;
    down_.reset();
}

void TextPickView::show(const Words& words, const Metrics& metrics) {
    lines_ = linesOf(words);
    line_ = part_ = -1;
    reading_ = false;
    // Du côté où elle cache le moins de textes ; en bas s'ils se valent.
    const auto hidden = [&](bool onTop) {
        const Rect bar = PickBar::layout(metrics, onTop, std::nullopt).bar;
        return std::count_if(lines_.begin(), lines_.end(),
                             [&](const TextLine& line) { return bar.contains(line.whole.box.center()); });
    };
    barOnTop_ = hidden(true) < hidden(false);
}

void TextPickView::close() {
    image_ = Layer{};
    dimmed_ = Layer{};
    lines_.clear();
    line_ = part_ = -1;
}

const Piece* TextPickView::chosen() const {
    if (line_ < 0) return nullptr;
    const TextLine& line = lines_[static_cast<std::size_t>(line_)];
    return part_ < 0 ? &line.whole : &line.parts[static_cast<std::size_t>(part_)];
}

std::optional<Rect> TextPickView::chosenBox() const {
    const Piece* piece = chosen();
    return piece ? std::optional(piece->box) : std::nullopt;
}

void TextPickView::choose(Point p, float u) {
    const int line = nearest(lines_, p, kReach * u, [](const TextLine& l) { return l.whole.box; });
    if (line < 0) return;
    if (line != line_) {
        line_ = line;
        part_ = -1;
        return;
    }
    const std::vector<Piece>& parts = lines_[static_cast<std::size_t>(line)].parts;
    if (parts.size() < 2) return;
    const int part = nearest(parts, p, 1e9f, [](const Piece& piece) { return piece.box; });
    part_ = part == part_ ? -1 : part;  // Encore une fois : la ligne entière revient.
}

void TextPickView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state) {
    canvas.clear(theme::kBackground);
    if (image_.width() == 0) return;
    const PickBar bar = PickBar::layout(metrics, barOnTop_, chosenBox());
    const float u = bar.u;
    const Strings& t = state.strings;
    canvas.copy(reading_ ? image_ : dimmed_, 0, 0);
    for (const TextLine& line : lines_) {
        const Rect box = line.whole.box.inset(-kAround * u);
        canvas.copyPart(image_, box);
        canvas.roundRectOutline(box, 5 * u, 1.2f * u, theme::kWhite.fade(0.5f));
    }
    if (const std::optional<Rect> box = chosenBox()) {
        canvas.roundRectOutline(box->inset(-(kAround + 1.5f) * u), 6 * u, 2.6f * u, theme::kBlueHigh);
    }

    std::string title;
    Text hint;
    if (const Piece* piece = chosen()) {
        title = t(Text::Quoted, piece->text);
        const bool narrows = part_ < 0 && lines_[static_cast<std::size_t>(line_)].parts.size() > 1;
        hint = narrows ? Text::TextPickNarrow : Text::TextPickDone;
    } else if (reading_) {
        title = t(Text::TextReading);
        hint = Text::TextReadingHint;
    } else {
        title = t(lines_.empty() ? Text::TextNone : Text::TextPickTitle);
        hint = lines_.empty() ? Text::TextNoneHint : Text::TextPickHint;
    }
    bar.draw(canvas, text_, t, title, t(hint), line_ >= 0, pressed_);
}

void TextPickView::touch(const TouchEvent& event, const Metrics& metrics) {
    if (image_.width() == 0) return;
    using Button = PickBar::Button;
    const PickBar bar = PickBar::layout(metrics, barOnTop_, chosenBox());
    const Point p = event.local;
    const auto hit = [&] { return bar.hit(p, line_ >= 0); };
    switch (event.action) {
        case TouchAction::Down:
            pressed_ = hit();
            if (pressed_ == Button::None && !bar.bar.contains(p)) down_ = p;
            break;
        case TouchAction::Move:
            if (down_ && length(p - *down_) > kReach * bar.u) down_.reset();
            if (hit() != pressed_) pressed_ = Button::None;
            break;
        case TouchAction::Up:
        case TouchAction::Cancel: {
            const Button button = std::exchange(pressed_, Button::None);
            const std::optional<Point> tapped = std::exchange(down_, std::nullopt);
            if (event.action == TouchAction::Cancel) break;
            if (tapped) choose(*tapped, bar.u);
            if (button == Button::Move) barOnTop_ = !bar.onTop;
            // En dernier : l'appli ferme cette vue pendant cet appel.
            if (button == Button::Confirm) actions_.closeTextPicker(*chosen());
            if (button == Button::Cancel) actions_.closeTextPicker(std::nullopt);
            break;
        }
    }
}

}  // namespace helix
