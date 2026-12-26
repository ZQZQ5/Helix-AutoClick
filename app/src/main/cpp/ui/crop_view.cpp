#include "ui/crop_view.h"

#include <utility>

#include "ui/theme.h"

namespace helix {
namespace {

// Cotes en dp.
constexpr float kReach = 24;     // Autour d'un coin ou du point de clic, pour l'attraper.
constexpr float kHandle = 6.5f;  // Rayon.
constexpr float kTapWidth = 96;  // Le cadre posé par un simple appui.
constexpr float kTapHeight = 56;
constexpr float kSmallest = 18;
constexpr float kDim = 0.38f;  // Clarté de ce qui est hors du cadre.

Point corner(const Rect& r, int index) {
    return {index % 2 == 0 ? r.x : r.right(), index < 2 ? r.y : r.bottom()};
}

Rect between(Point a, Point b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(a.x - b.x), std::fabs(a.y - b.y)};
}

}  // namespace

void CropView::open(Layer image) {
    dimmed_ = image;
    dimmed_.dim(kDim);
    image_ = std::move(image);
    frame_.reset();
    click_ = {0.5f, 0.5f};
    barOnTop_ = false;
    pressed_ = PickBar::Button::None;
    hold_ = Hold::None;
}

void CropView::close() {
    image_ = Layer{};
    dimmed_ = Layer{};
}

Point CropView::clickPoint() const {
    return {frame_->x + click_.x * frame_->w, frame_->y + click_.y * frame_->h};
}

Rect CropView::bounded(Rect r) const {
    const auto w = static_cast<float>(image_.width());
    const auto h = static_cast<float>(image_.height());
    r.w = std::min(std::round(r.w), w);
    r.h = std::min(std::round(r.h), h);
    r.x = clampSafe(std::round(r.x), 0, w - r.w);
    r.y = clampSafe(std::round(r.y), 0, h - r.h);
    return r;
}

// --- Dessin ------------------------------------------------------------------------------------

void CropView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state) {
    canvas.clear(theme::kBackground);
    if (image_.width() == 0) return;
    const PickBar bar = PickBar::layout(metrics, barOnTop_, frame_);
    const float u = bar.u;
    canvas.copy(frame_ ? dimmed_ : image_, 0, 0);
    if (frame_) {
        canvas.copyPart(image_, *frame_);
        canvas.roundRectOutline(frame_->inset(-2 * u), 3 * u, 2 * u, theme::kBlueHigh);
        for (int i = 0; i < 4; ++i) {
            const Point at = corner(*frame_, i);
            canvas.circle(at, (kHandle + 2) * u, theme::kBackground.fade(0.7f));
            canvas.circle(at, kHandle * u, theme::kWhite);
        }
        // Le point de clic, cerclé de sombre pour rester visible sur toutes les couleurs.
        const Point at = clickPoint();
        canvas.ring(at, 11 * u, 4.4f * u, theme::kBackground.fade(0.7f));
        canvas.ring(at, 11 * u, 2.2f * u, theme::kWhite);
        canvas.circle(at, 4.6f * u, theme::kBackground.fade(0.7f));
        canvas.circle(at, 3.2f * u, theme::kBlueHigh);
    }
    const Strings& t = state.strings;
    bar.draw(canvas, text_, t, t(frame_ ? Text::CropDone : Text::CropTitle),
             t(frame_ ? Text::CropClick : Text::CropHint), frame_.has_value(), pressed_);
}

// --- Toucher -----------------------------------------------------------------------------------

void CropView::grab(Point p, float u) {
    if (frame_) {
        // Le point de clic d'abord : sur un petit cadre, les coins sont tout près.
        if (length(clickPoint() - p) < kReach * 0.75f * u) {
            hold_ = Hold::Click;
            grabOffset_ = clickPoint() - p;
            return;
        }
        for (int i = 0; i < 4; ++i) {
            if (length(corner(*frame_, i) - p) > kReach * u) continue;
            hold_ = Hold::Corner;
            grabOffset_ = corner(*frame_, i) - p;
            anchor_ = corner(*frame_, 3 - i);
            return;
        }
        if (frame_->contains(p)) {
            hold_ = Hold::Frame;
            grabOffset_ = Point{frame_->x, frame_->y} - p;
            return;
        }
    }
    hold_ = Hold::Drawing;
    anchor_ = p;
    grabOffset_ = {};
}

void CropView::drag(Point p, float u) {
    const Point to = p + grabOffset_;
    switch (hold_) {
        case Hold::Drawing:
            // Un doigt qui tremble n'est pas encore un cadre.
            if (length(p - anchor_) < kDragSlop * u) return;
            click_ = {0.5f, 0.5f};
            [[fallthrough]];
        case Hold::Corner: frame_ = bounded(between(anchor_, to)); break;
        case Hold::Frame: frame_ = bounded({to.x, to.y, frame_->w, frame_->h}); break;
        case Hold::Click:
            click_ = {clampSafe((to.x - frame_->x) / std::max(1.f, frame_->w), 0, 1),
                      clampSafe((to.y - frame_->y) / std::max(1.f, frame_->h), 0, 1)};
            break;
        case Hold::None: break;
    }
}

void CropView::release(float u) {
    const Hold held = std::exchange(hold_, Hold::None);
    if (held == Hold::Drawing && (!frame_ || !frame_->inset(-1).contains(anchor_))) {
        // Un simple appui : un cadre tout prêt autour du doigt, à ajuster.
        frame_ = bounded(Rect::around(anchor_, kTapWidth * u, kTapHeight * u));
        click_ = {0.5f, 0.5f};
    }
    if (!frame_) return;
    const float least = std::max(kSmallest * u, static_cast<float>(kMinPicture));
    if (frame_->w < least || frame_->h < least) {
        frame_ = bounded(Rect::around(frame_->center(), std::max(frame_->w, least),
                                      std::max(frame_->h, least)));
    }
}

void CropView::touch(const TouchEvent& event, const Metrics& metrics) {
    if (image_.width() == 0) return;
    using Button = PickBar::Button;
    const PickBar bar = PickBar::layout(metrics, barOnTop_, frame_);
    const auto hit = [&] { return bar.hit(event.local, frame_.has_value()); };
    switch (event.action) {
        case TouchAction::Down:
            pressed_ = hit();
            if (pressed_ == Button::None && !bar.bar.contains(event.local)) grab(event.local, bar.u);
            break;
        case TouchAction::Move:
            drag(event.local, bar.u);
            if (hit() != pressed_) pressed_ = Button::None;
            break;
        case TouchAction::Up:
        case TouchAction::Cancel: {
            if (hold_ != Hold::None) release(bar.u);
            const Button button = std::exchange(pressed_, Button::None);
            if (event.action == TouchAction::Cancel || button == Button::None) break;
            if (button == Button::Move) {
                barOnTop_ = !bar.onTop;
                break;
            }
            // En dernier : l'appli ferme cette vue pendant cet appel.
            if (button == Button::Confirm) {
                actions_.closeImagePicker(ImagePick{*frame_, click_});
            } else {
                actions_.closeImagePicker(std::nullopt);
            }
            break;
        }
    }
}

}  // namespace helix
