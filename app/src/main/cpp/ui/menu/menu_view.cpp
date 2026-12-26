#include "ui/menu/menu_view.h"

#include "ui/menu/clicker_page.h"
#include "ui/menu/cursor_page.h"
#include "ui/menu/general_page.h"
#include "ui/menu/host.h"
#include "ui/menu/tool_pages.h"

namespace helix {

MenuView::MenuView(TextEngine& text, Actions& actions)
    : actions_(actions), host_(std::make_unique<menu::Host>(text, actions)) {
    open();
}

MenuView::~MenuView() = default;

void MenuView::open() { host_->open(std::make_unique<menu::GeneralPage>(*host_, actions_)); }

void MenuView::openTool(Tool tool) {
    open();
    switch (tool) {
        case Tool::Clicker:
            host_->push(std::make_unique<menu::ClickerPage>(*host_, actions_));
            break;
        case Tool::Recorder: host_->push(std::make_unique<menu::RecorderPage>()); break;
        case Tool::Capture: host_->push(std::make_unique<menu::CapturePage>()); break;
    }
}

void MenuView::openCursor(int id) {
    openTool(Tool::Clicker);
    host_->push(std::make_unique<menu::CursorPage>(*host_, actions_, id));
}

bool MenuView::draw(Canvas& canvas, const Metrics& metrics, const UiState& state, float dt) {
    return host_->draw(canvas, metrics, state, dt);
}

void MenuView::touch(const TouchEvent& event, const Metrics& metrics, const UiState& state) {
    host_->touch(event, metrics, state);
}

}  // namespace helix
