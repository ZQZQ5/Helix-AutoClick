// Dessine les vues de l'appli dans des images BMP, pour juger le rendu sans téléphone.
// Usage : preview <dossier de sortie> [nom de scène]

#include <windows.h>

#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "app/app.h"
#include "support/fakes.h"
#include "ui/picker_view.h"

using namespace helix;
using namespace helix::testing::panel;

namespace {

class GdiText final : public TextRasterizer {
public:
    GdiText() {
        for (const char* file : {"Inter-Regular.otf", "Inter-SemiBold.otf", "JetBrainsMono-Regular.ttf",
                                 "JetBrainsMono-SemiBold.ttf"}) {
            AddFontResourceExA((std::string(HELIX_FONTS "/") + file).c_str(), FR_PRIVATE, nullptr);
        }
    }
    TextMask rasterize(const std::string& utf8, TextStyle style) override {
        std::wstring text(static_cast<std::size_t>(MultiByteToWideChar(
                              CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0)), L' ');
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), text.data(),
                            static_cast<int>(text.size()));
        HDC dc = CreateCompatibleDC(nullptr);
        HFONT font = CreateFontW(-static_cast<int>(std::lround(style.size)), 0, 0, 0,
                                 400, 0, 0, 0, DEFAULT_CHARSET,
                                 OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, 0, face(style.font));
        SelectObject(dc, font);
        SetTextCharacterExtra(dc, static_cast<int>(std::lround(style.size * style.tracking)));
        SIZE size{};
        GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
        TEXTMETRICW tm{};
        GetTextMetricsW(dc, &tm);
        TextMask mask;
        mask.width = size.cx + 2;
        mask.height = size.cy;
        mask.baseline = tm.tmAscent;
        mask.advance = static_cast<float>(size.cx);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), mask.width, -mask.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* bits = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        SelectObject(dc, bitmap);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        TextOutW(dc, 0, 0, text.c_str(), static_cast<int>(text.size()));
        GdiFlush();
        const auto* src = static_cast<const std::uint32_t*>(bits);
        for (int i = 0; i < mask.width * mask.height; ++i) {
            mask.coverage.push_back(static_cast<std::uint8_t>(src[i] >> 8 & 0xFF));
        }
        DeleteDC(dc);
        DeleteObject(bitmap);
        DeleteObject(font);
        return mask;
    }

private:
    static const wchar_t* face(Font font) {
        switch (font) {
            case Font::SemiBold: return L"Inter Semi Bold";
            case Font::Mono: return L"JetBrains Mono";
            case Font::MonoSemiBold: return L"JetBrains Mono SemiBold";
            case Font::Regular: break;
        }
        return L"Inter";
    }
};

struct Image {
    int w, h;
    std::vector<std::uint32_t> px;
    Image(int width, int height)
        : w(width), h(height), px(static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {}
    Canvas canvas() { return {px.data(), w, h, static_cast<std::size_t>(w) * 4}; }

    void over(const Image& top, int x0, int y0) {
        for (int y = 0; y < top.h; ++y) {
            for (int x = 0; x < top.w; ++x) {
                const int dx = x + x0, dy = y + y0;
                if (dx < 0 || dy < 0 || dx >= w || dy >= h) continue;
                const std::uint32_t s = top.px[static_cast<std::size_t>(y * top.w + x)];
                std::uint32_t& d = px[static_cast<std::size_t>(dy * w + dx)];
                const std::uint32_t keep = 255 - (s >> 24);
                std::uint32_t out = 0;
                for (int shift = 0; shift < 32; shift += 8) {
                    out |= std::min(255u, (s >> shift & 0xFF) + (d >> shift & 0xFF) * keep / 255) << shift;
                }
                d = out;
            }
        }
    }
    void save(const std::string& path) const {
        std::vector<std::uint32_t> bgra(px);
        for (auto& p : bgra) p = (p & 0xFF00FF00u) | (p & 0xFF) << 16 | (p >> 16 & 0xFF);
        BITMAPFILEHEADER file{0x4D42, 0, 0, 0, sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)};
        const auto bytes = static_cast<DWORD>(bgra.size() * 4);
        file.bfSize = file.bfOffBits + bytes;
        BITMAPINFOHEADER head{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, bytes, 0, 0, 0, 0};
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(&file), sizeof file);
        out.write(reinterpret_cast<const char*>(&head), sizeof head);
        out.write(reinterpret_cast<const char*>(bgra.data()), bytes);
    }
};

struct Screen {
    int w, h;
    float density;
    Insets insets;
};
constexpr Screen kPhone{1080, 2408, 3.f, {0, 108, 0, 144}};
constexpr Screen kLandscape{2408, 1080, 3.f, {108, 72, 0, 0}};
constexpr Screen kTablet{2560, 1600, 2.f, {0, 48, 0, 48}};
constexpr Screen kSmall{480, 800, 1.5f, {0, 36, 0, 0}};
constexpr Screen kSplit{1080, 1150, 3.f, {0, 0, 0, 144}};

// Une version qui figure au journal.
struct InstalledPlatform final : testing::NoPlatform {
    Version appVersion() const override { return {0, 0, 4}; }
};

// L'appli entière dans une image, avec de quoi la manipuler comme au doigt.
class Stage {
public:
    Stage(const Screen& screen, const Config& config, const std::string& path, bool service = true)
        : screen_(screen), path_(path) {
        saveConfig(config, path);
        app_ = std::make_unique<App>(std::make_unique<InstalledPlatform>(), std::make_unique<GdiText>(),
                                     path, config.language);
        app_->setHomeInsets(screen.insets);
        app_->setScreen({static_cast<float>(screen.w), static_cast<float>(screen.h)}, {},
                        screen.density);
        app_->setServiceConnected(service);
        settle();
    }
    ~Stage() { std::remove(path_.c_str()); }

    void show(const AppInfo& app) {
        app_->appInFront(app);
        settle();
    }
    void offer(const Release& release) {
        app_->releaseFound(release);
        settle();
    }
    // Android a donné son accord il y a `seconds` secondes.
    void record(int seconds) {
        tapPanel(kRecord);
        app_->recordingStarted();
        Sleep(static_cast<DWORD>(seconds) * 1000);
        settle();
    }
    void answerSearch(bool reached) {
        if (reached) {
            app_->releaseFound({{0, 0, 4}, "", "https://exemple/helix.apk", 100});
        } else {
            app_->updateSearchFailed();
        }
        settle();
    }
    void pause() { tapPanel(kPause); }
    void finishVideo() {
        tapPanel(kRecord);
        app_->recordingStopped(App::RecordingEnd::Saved);
        settle(30);
    }
    // « Cliquer sur une image » : l'écran figé, un cadre autour du titre, et peut-être « Valider ».
    void frame(Point from, Point to, bool confirm, bool draw = true) {
        openTool(Tool::Clicker);
        scrollMenu(5000);
        Image under(screen_.w, screen_.h);
        Canvas canvas = under.canvas();
        app_->draw(kHomeSurface, canvas, screen_.density, 1);
        touchCenterOf(false);
        const ScreenImage image{under.px.data(), under.w, under.h, static_cast<std::size_t>(under.w) * 4};
        app_->pickCaptured(&image);
        settle(2);
        if (!draw) return;
        for (const auto& [action, at] : {std::pair{TouchAction::Down, from}, std::pair{TouchAction::Move, from + (to - from) * 0.5f},
                                         std::pair{TouchAction::Move, to}, std::pair{TouchAction::Up, to}}) {
            app_->touch(kPickerSurface, {action, at * screen_.density, at * screen_.density});
        }
        settle(2);
        if (!confirm) return;
        const Point valid{screen_.w * 0.72f, screen_.h - (48 + 14 + 23) * screen_.density};
        tap(kPickerSurface, valid);
    }
    void tapMenu(float height) { tap(kMenuSurface, {screen_.w * 0.4f, screen_.h * height}); }
    // « Cliquer sur un texte » : ce qui est lu sur l'écran principal, puis un appui, et peut-être
    // « Valider ». `gold` : un nombre en plus, en bas.
    void read(std::optional<Point> tap1, bool again, bool confirm, bool gold = false) {
        openTool(Tool::Clicker);
        scrollMenu(5000);
        Image under(screen_.w, screen_.h);
        Canvas canvas = under.canvas();
        app_->draw(kHomeSurface, canvas, screen_.density, 1);
        touchCenterOf(true);
        const ScreenImage image{under.px.data(), under.w, under.h, static_cast<std::size_t>(under.w) * 4};
        app_->pickCaptured(&image);
        settle(2);
        if (!tap1) return;
        const float d = screen_.density;
        const auto box = [d](float x, float y, float w, float h) { return Rect{x * d, y * d, w * d, h * d}; };
        Words words{{"Helix", box(58, 62, 44, 18), 0},      {"Autoclick", box(66, 207, 72, 16), 1},
                    {"Activé", box(88, 229, 38, 12), 2},    {"Vidéo", box(243, 207, 46, 16), 3},
                    {"Capture", box(72, 400, 60, 16), 4}};
        if (gold) words = {{"1", box(72, 400, 10, 16), 0}, {"250", box(86, 400, 40, 16), 0}};
        app_->pickRead(&words);
        settle(2);
        for (int i = 0; i < (again ? 2 : 1); ++i) tap(kPickerSurface, *tap1 * d);
        settle(2);
        if (!confirm) return;
        tap(kPickerSurface, {screen_.w * 0.72f, screen_.h - (48 + 14 + 23) * d});
    }
    // Un des boutons d'ajout, en bas de la page Autoclick, avant « Votre doigt ».
    void touchCenterOf(bool text) {
        for (float y = screen_.h * 0.95f; y > screen_.h * 0.3f && !picking(); y -= 14 * screen_.density) {
            const Point at{screen_.w * 0.5f, y};
            app_->touch(kMenuSurface, {TouchAction::Down, at, at});
            app_->touch(kMenuSurface, {TouchAction::Up, at, at});
            if (!text && picking()) {  // Le premier trouvé en remontant est celui du texte.
                app_->pickCaptured(nullptr);
                text = true;
                y -= 40 * screen_.density;
            }
        }
    }
    bool picking() const {
        const auto all = app_->windows();
        return std::all_of(all.begin(), all.end(), [](const WindowSpec& w) { return w.opacity == 0; });
    }
    void shoot(bool saved) {
        const Rect b = bounds(kPanelSurface);
        const Point at = kCapture * screen_.density;
        for (const TouchAction action : {TouchAction::Down, TouchAction::Up}) {
            app_->touch(kPanelSurface, {action, at, Point{b.x, b.y} + at});
        }
        app_->screenshotDone(saved);
        settle(30);
    }
    // Les outils, en haut de la première page du menu.
    enum class Tool { Clicker = 267, Recorder = 320, Capture = 374 };  // Hauteur, en dp.
    void openTool(Tool tool) {
        tapPanel(kSettings);
        tap(kMenuSurface, Point{180, static_cast<float>(tool)} * screen_.density);
    }
    void tapPanel(Point button) { tap(kPanelSurface, button * screen_.density); }
    void tap(SurfaceId surface, Point local) {
        const Rect b = bounds(surface);
        app_->touch(surface, {TouchAction::Down, local, Point{b.x, b.y} + local});
        app_->touch(surface, {TouchAction::Up, local, Point{b.x, b.y} + local});
        settle();
    }
    void hold(int cursorId) {
        const SurfaceId surface = kFirstCursorSurface + cursorId;
        const Rect b = bounds(surface);
        app_->touch(surface, {TouchAction::Down, {b.w / 2, b.h / 2}, b.center()});
        settle(40);
        app_->touch(surface, {TouchAction::Up, {b.w / 2, b.h / 2}, b.center()});
        settle();
    }
    // Fait glisser le menu vers le haut, puis attend avant de lever le doigt : aucun élan.
    void scrollMenu(float dp) {
        const Point from = bounds(kMenuSurface).center();
        const Point start = from - Point{0, 10} * screen_.density;
        const Point to = start - Point{0, dp} * screen_.density;
        app_->touch(kMenuSurface, {TouchAction::Down, from, from});
        app_->touch(kMenuSurface, {TouchAction::Move, start, start});
        app_->touch(kMenuSurface, {TouchAction::Move, to, to});
        settle();
        app_->touch(kMenuSurface, {TouchAction::Up, to, to});
        settle();
    }
    // Redessine tout assez longtemps pour finir les animations.
    void settle(int frames = 30) {
        for (int i = 0; i < frames; ++i) {
            for (const WindowSpec& w : app_->windows()) paint(w.surface, w.bounds);
            Sleep(16);
        }
    }
    Image render() {
        Image all(screen_.w, screen_.h);
        Canvas canvas = all.canvas();
        app_->draw(kHomeSurface, canvas, screen_.density, 1);
        Sleep(120);  // L'écran principal finit ses transitions d'un coup.
        for (int i = 0; i < 30; ++i) {
            app_->draw(kHomeSurface, canvas, screen_.density, 1);
            Sleep(16);
        }
        for (const WindowSpec& w : app_->windows()) {
            all.over(paint(w.surface, w.bounds), static_cast<int>(w.bounds.x),
                     static_cast<int>(w.bounds.y));
        }
        return all;
    }
    // Vrai si l'écran principal ne ressemble plus au dernier appel ; faux la première fois.
    bool changed() {
        Image now = render();
        const bool different = !last_.empty() && now.px != last_;
        last_ = std::move(now.px);
        return different;
    }
    void save(const std::string& file) { render().save(file); }

private:
    Rect bounds(SurfaceId surface) const {
        for (const WindowSpec& w : app_->windows()) {
            if (w.surface == surface) return w.bounds;
        }
        return {};
    }
    Image paint(SurfaceId surface, Rect b) {
        Image image(std::max(1, static_cast<int>(b.w)), std::max(1, static_cast<int>(b.h)));
        Canvas canvas = image.canvas();
        app_->draw(surface, canvas, screen_.density, 1);
        return image;
    }

    Screen screen_;
    std::string path_;
    std::vector<std::uint32_t> last_;
    std::unique_ptr<App> app_;
};

// Quatre curseurs : d'origine, à couleur surveillée, suiveur teinté, désactivé.
Config sample(Language language) {
    Config config;
    config.language = language;
    config.overlayVisible = true;
    config.cursors.front().position = {0.22f, 0.2f};
    Cursor* color = config.addCursor({0.5f, 0.27f});
    color->watch = {ScreenRule::Is, 0x22C55E, 12, true};
    Cursor* follower = config.addCursor({0.3f, 0.42f});
    follower->trigger = Trigger::After;
    follower->linkedTo = 1;
    follower->linkDelay = {250, Unit::Milliseconds};
    follower->linkSpread = {true, {800, Unit::Milliseconds}};
    config.timing.intervalSpread = {true, {300, Unit::Milliseconds}};
    follower->tint = 0xF5A524;
    config.addCursor({0.62f, 0.45f})->enabled = false;
    return config;
}

struct Scene {
    const char* name;
    std::function<void(const std::string& file, const std::string& config)> render;
};

}  // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    const auto plain = [](const Screen& screen, Language language, bool visible, bool service = true) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.overlayVisible = visible;
            Stage(screen, c, config, service).save(file);
        };
    };
    const auto menu = [](const Screen& screen, Language language, int cursor) {
        return [=](const std::string& file, const std::string& config) {
            Stage stage(screen, sample(language), config);
            if (cursor == 0) stage.tapPanel(kSettings); else stage.hold(cursor);
            stage.save(file);
        };
    };
    // Une section plus bas dans une page, avec de quoi la remplir.
    const auto below = [](Language language, int cursor, float scroll) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.pauseOnTouch = true;
            c.cursors.front().method = ClickMethod::Direct;
            Stage stage(kPhone, c, config);
            if (cursor == 0) stage.openTool(Stage::Tool::Clicker); else stage.hold(cursor);
            stage.scrollMenu(scroll);
            stage.save(file);
        };
    };
    const auto picker = [](const Screen& screen, Language language, Point start) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.overlayVisible = false;  // Ce que voit la capture : Helix s'est effacé.
            Image shot = Stage(screen, c, config).render();
            Layer frozen;
            frozen.assign(shot.px.data(), shot.w, shot.h, static_cast<std::size_t>(shot.w) * 4);
            testing::NoActions silent;
            TextEngine text(std::make_unique<GdiText>());
            PickerView view(text, silent, [](const Layer& image, Point at) {
                return colorAt({image.row(0), image.width(), image.height(),
                                static_cast<std::size_t>(image.width()) * 4},
                               at);
            });
            view.open(std::move(frozen), start, false);
            const Strings strings(c.language);
            const Size size{static_cast<float>(shot.w), static_cast<float>(shot.h)};
            Canvas canvas = shot.canvas();
            view.draw(canvas, {size, screen.density, 1}, {true, false, false, true, c, strings});
            shot.save(file);
        };
    };
    // L'écran principal avec une version à installer. `closed` : l'annonce a déjà été fermée.
    enum class Step { Offered, Unknown, Half, Installing, Failed };
    const auto update = [](const Screen& screen, Language language, Step step, bool closed,
                           bool service = true, int items = 3) {
        return [=](const std::string& file, const std::string&) {
            Config c;
            c.language = language;
            c.overlayVisible = true;
            if (closed) c.dismissedUpdate = {0, 3, 0};
            std::string notes = "### Nouveau\n";
            for (int i = 0; i < items; ++i) {
                notes += "- **Pipette** : choisir une couleur directement à l'écran, avec une loupe.\n";
            }
            UpdateFlow flow(Version{0, 2, 0});
            flow.found({Version{0, 3, 0}, notes, "https://exemple/helix.apk",
                        step == Step::Unknown ? 0 : 100});
            testing::NoActions silent;
            TextEngine text(std::make_unique<GdiText>());
            HomeView view(text, silent);
            view.setInsets(screen.insets);
            const Strings strings(language);
            Image image(screen.w, screen.h);
            Canvas canvas = image.canvas();
            const Metrics metrics{{static_cast<float>(screen.w), static_cast<float>(screen.h)},
                                  screen.density, 1};
            const auto settle = [&] {
                const UiState state{service, false, true, true, c, strings, &flow};
                for (int i = 0; i < 10; ++i) view.draw(canvas, metrics, state, 0.35f);
            };
            settle();
            if (step != Step::Offered) flow.start();
            if (step == Step::Half) flow.downloaded(42);
            if (step == Step::Installing) flow.installing();
            if (step == Step::Failed) flow.stopped(true);
            settle();
            image.save(file);
        };
    };
    // Pendant l'utilisation, l'annonce déjà fermée : la pastille du panneau et le menu.
    const auto noticed = [](const Screen& screen, Language language, std::vector<Point> taps) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.dismissedUpdate = {0, 3, 0};
            Stage stage(screen, c, config);
            stage.offer({{0, 3, 0}, "- Nouveau", "https://exemple/helix.apk", 100});
            for (const Point tap : taps) stage.tapPanel(tap);
            stage.save(file);
        };
    };
    // Dans un jeu qui a sa config, avec deux générales. `back` : la page d'avant, le menu.
    const auto configs = [](const Screen& screen, Language language, int back) {
        return [=](const std::string& file, const std::string& config) {
            const AppInfo game{"com.jeu", "Mon jeu"};
            Config c = sample(language);
            c.addGeneral();
            c.enableApp({"com.lecture", "Lecteur"});
            c.enableApp(game);
            Stage stage(screen, c, config);
            stage.show(game);
            stage.openTool(Stage::Tool::Clicker);
            if (back == 0) stage.tap(kMenuSurface, Point{180, 172} * screen.density);
            stage.save(file);
        };
    };
    // En haut du menu : la version installée, puis ses nouveautés.
    // La recherche à la demande, et sa réponse : « À jour », ou l'échec.
    const auto search = [](Language language, bool reached) {
        return [=](const std::string& file, const std::string& config) {
            Stage stage(kPhone, sample(language), config);
            stage.tapPanel(kSettings);
            stage.tap(kMenuSurface, Point{120, 172} * kPhone.density);
            stage.answerSearch(reached);
            stage.save(file);
        };
    };
    const auto version = [](Language language, bool open) {
        return [=](const std::string& file, const std::string& config) {
            Stage stage(kPhone, sample(language), config);
            stage.tapPanel(kSettings);
            if (open) stage.tap(kMenuSurface, {540, 350});
            stage.save(file);
        };
    };
    // « Accès refusé ? », tout en bas de l'écran, ouvre l'explication.
    const auto blocked = [](const Screen& screen, Language language) {
        return [=](const std::string& file, const std::string& config) {
            Config c;
            c.language = language;
            Stage stage(screen, c, config, false);
            const Point link{screen.w * (screen.w > screen.h ? 0.15f : 0.5f),
                             screen.h - screen.insets.bottom - 42 * screen.density};
            const float top = screen.w > screen.h ? 0.6f * static_cast<float>(screen.h) : link.y;
            for (float y = link.y; y >= top && !stage.changed(); y -= 12 * screen.density) {
                stage.tap(kHomeSurface, {link.x, y});
            }
            stage.save(file);
        };
    };
    // Un glissement vers le haut, un autre en biais.
    const auto swipe = [](const Screen& screen, Language language, bool openMenu) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.cursors[0].position = {0.3f, 0.5f};
            c.cursors[0].setMotion(Motion::Swipe);
            c.cursors[2].position = {0.25f, 0.7f};
            c.cursors[2].setMotion(Motion::Swipe);
            c.cursors[2].swipeBy = {0.4f, 0.1f};
            Stage stage(screen, c, config);
            if (openMenu) {
                stage.hold(3);
                stage.scrollMenu(420);
            }
            stage.save(file);
        };
    };
    const auto tool = [](Language language, Stage::Tool page, Sound sound) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.recording.sound = sound;
            Stage stage(kPhone, c, config);
            stage.openTool(page);
            stage.save(file);
        };
    };
    const auto recording = [](const Screen& screen, bool compact, int seconds) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(Language::French);
            Stage stage(screen, c, config);
            stage.record(seconds);
            if (compact) stage.tapPanel(kLogo);
            stage.save(file);
        };
    };
    const auto filmed = [](bool compact, bool ended) {
        return [=](const std::string& file, const std::string& config) {
            Stage stage(kPhone, sample(Language::French), config);
            stage.record(3);
            if (ended) stage.finishVideo(); else stage.pause();
            if (compact) stage.tapPanel(kLogo);
            stage.save(file);
        };
    };
    const auto shot = [](bool saved) {
        return [=](const std::string& file, const std::string& config) {
            Stage stage(kPhone, sample(Language::French), config);
            stage.shoot(saved);
            stage.save(file);
        };
    };
    const auto image = [](Language language, bool confirm, bool draw = true) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.cursors.resize(1);
            Stage stage(kPhone, c, config);
            stage.frame({26, 112}, {164, 268}, confirm, draw);
            if (confirm) stage.scrollMenu(560);
            stage.save(file);
            for (int i = 1; i < 4; ++i) std::remove((config + ".image" + std::to_string(i)).c_str());
        };
    };
    const auto text = [](Language language, std::optional<Point> at, bool confirm, bool gold = false) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.cursors.resize(1);
            Stage stage(kPhone, c, config);
            stage.read(at, false, confirm, gold);
            stage.save(file);
        };
    };
    // Si « Récupérer » et une couleur sont là : cliquer dessus, attendre, et la suite.
    const auto story = [](Language language, int scenario, float scroll) {
        return [=](const std::string& file, const std::string& config) {
            Config c = sample(language);
            c.cursors.resize(3);
            c.cursors[2] = Cursor{};
            c.cursors[2].id = 3;
            c.cursors[2].position = {0.7f, 0.6f};
            const int first = c.addScenario()->id;
            const int second = c.addScenario()->id;
            Scenario& one = *c.findScenario(first);
            one.conditions.resize(2);
            one.conditions[0].rule = one.conditions[1].rule = ScreenRule::Is;
            one.conditions[0].target = Target::Text;
            one.conditions[0].text = "Récupérer";
            one.conditions[1].choose(0x22C55E);
            c.addStep(first, {StepKind::ClickTarget});
            c.addStep(first, {StepKind::Wait, 0, 1, {2'000, Unit::Seconds}});
            c.addStep(first, {StepKind::Cursor, 3, 2});
            c.addStep(first, {StepKind::Screenshot});
            c.findScenario(second)->conditions.resize(1);
            c.findScenario(second)->conditions[0].rule = ScreenRule::Is;
            c.findScenario(second)->conditions[0].target = Target::Image;
            c.addStep(second, {StepKind::ClickTarget});
            Stage stage(kPhone, c, config);
            stage.openTool(Stage::Tool::Clicker);
            stage.scrollMenu(scenario == 0 ? scroll : 5000);
            if (scenario > 0) {
                stage.tapMenu(0.573f);
                stage.scrollMenu(scroll);
            }
            stage.save(file);
        };
    };
    const Scene scenes[] = {
        {"scenario_liste", story(Language::French, 0, 900)},
        {"scenario_si", story(Language::French, 1, 0)},
        {"scenario_alors", story(Language::French, 1, 430)},
        {"scenario_ensuite", story(Language::French, 1, 5000)},
        {"scenario_en", story(Language::English, 1, 200)},
        {"texte_lecture", text(Language::French, std::nullopt, false)},
        {"texte_choix", text(Language::French, Point{100, 214}, false)},
        {"texte_reglages", text(Language::French, Point{100, 214}, true)},
        {"nombre_reglages", text(Language::French, Point{100, 408}, true, true)},
        {"nombre_reglages_en", text(Language::English, Point{100, 408}, true, true)},
        {"image_debut", image(Language::French, false, false)},
        {"image_cadre", image(Language::French, false)},
        {"image_reglages", image(Language::French, true)},
        {"image_reglages_en", image(Language::English, true)},
        {"recherche_a_jour", search(Language::French, true)},
        {"recherche_echec", search(Language::French, false)},
        {"recherche_en", search(Language::English, true)},
        {"outil_autoclick", tool(Language::French, Stage::Tool::Clicker, Sound::None)},
        {"outil_capture", tool(Language::French, Stage::Tool::Capture, Sound::None)},
        {"outil_video", tool(Language::French, Stage::Tool::Recorder, Sound::Apps)},
        {"outil_video_en", tool(Language::English, Stage::Tool::Recorder, Sound::Apps)},
        {"video", recording(kPhone, false, 7)},
        {"video_mini", recording(kPhone, true, 1)},
        {"video_paysage", recording(kLandscape, false, 2)},
        {"video_pause", filmed(false, false)},
        {"video_pause_mini", filmed(true, false)},
        {"video_finie", filmed(false, true)},
        {"capture_ok", shot(true)},
        {"capture_ratee", shot(false)},
        {"autorisation", plain(kPhone, Language::French, false, false)},
        {"autorisation_en", plain(kPhone, Language::English, false, false)},
        {"masque_en", plain(kPhone, Language::English, false)},
        {"pret", plain(kPhone, Language::French, true)},
        {"marche", [](const std::string& file, const std::string& config) {
             Stage stage(kPhone, sample(Language::French), config);
             stage.tapPanel(kRun);
             stage.save(file);
         }},
        {"mini", [](const std::string& file, const std::string& config) {
             Stage stage(kPhone, sample(Language::French), config);
             stage.tapPanel(kRun);
             stage.tapPanel(kLogo);
             stage.save(file);
         }},
        {"menu", menu(kPhone, Language::French, 0)},
        {"menu_en", menu(kPhone, Language::English, 0)},
        {"menu_curseur", menu(kPhone, Language::French, 1)},
        {"menu_couleur", menu(kPhone, Language::French, 2)},
        {"menu_attente", [](const std::string& file, const std::string& config) {
             Config c = sample(Language::French);
             c.cursors[1].ownTiming = true;
             c.cursors[1].timing.clickLimit = 1;
             Stage stage(kPhone, c, config);
             stage.hold(2);
             stage.scrollMenu(420);
             stage.scrollMenu(420);
             stage.save(file);
         }},
        {"menu_serie", [](const std::string& file, const std::string& config) {
             Config c = sample(Language::French);
             c.cursors[1].ownTiming = true;
             c.cursors[1].timing.clickLimit = 1;
             Stage stage(kPhone, c, config);
             stage.hold(2);
             stage.scrollMenu(400);
             stage.save(file);
         }},
        {"un_seul_outil", [](const std::string& file, const std::string& config) {
             Config c = sample(Language::French);
             c.tools = {true, false, false};
             Stage(kPhone, c, config).save(file);
         }},
        {"menu_suiveur_en", menu(kPhone, Language::English, 3)},
        {"menu_doigt", below(Language::French, 0, 330)},
        {"menu_doigt_en", below(Language::English, 0, 330)},
        {"menu_methode", below(Language::French, 1, 60)},
        {"menu_methode_en", below(Language::English, 1, 60)},
        {"menu_maj", below(Language::French, 0, 5000)},
        {"menu_maj_en", below(Language::English, 0, 5000)},
        {"maj", update(kPhone, Language::French, Step::Offered, false)},
        {"maj_en", update(kPhone, Language::English, Step::Offered, false)},
        {"maj_longue", update(kPhone, Language::French, Step::Offered, false, true, 20)},
        {"maj_en_cours", update(kPhone, Language::French, Step::Half, false)},
        {"maj_taille_inconnue_en", update(kPhone, Language::English, Step::Unknown, false)},
        {"maj_installation", update(kPhone, Language::French, Step::Installing, false)},
        {"maj_echec_en", update(kPhone, Language::English, Step::Failed, false)},
        {"maj_paysage", update(kLandscape, Language::French, Step::Offered, false, true, 20)},
        {"maj_petit", update(kSmall, Language::English, Step::Offered, false, true, 20)},
        {"maj_ligne", update(kPhone, Language::French, Step::Offered, true)},
        {"maj_ligne_en_cours_en", update(kPhone, Language::English, Step::Half, true)},
        {"maj_ligne_echec", update(kPhone, Language::French, Step::Failed, true)},
        {"maj_ligne_autorisation", update(kPhone, Language::French, Step::Offered, true, false)},
        {"maj_ligne_paysage", update(kLandscape, Language::English, Step::Offered, true)},
        {"maj_ligne_petit", update(kSmall, Language::French, Step::Failed, true)},
        {"menu_paysage", menu(kLandscape, Language::French, 0)},
        {"paysage", plain(kLandscape, Language::French, true)},
        {"tablette", plain(kTablet, Language::English, true)},
        {"petit", plain(kSmall, Language::French, true)},
        {"petit_menu", menu(kSmall, Language::French, 2)},
        {"pipette", picker(kPhone, Language::French, {402, 1470})},
        {"pipette_bas", picker(kPhone, Language::English, {905, 2110})},
        {"pipette_paysage", picker(kLandscape, Language::French, {300, 190})},
        {"bloque", blocked(kPhone, Language::French)},
        {"bloque_en", blocked(kPhone, Language::English)},
        {"bloque_petit", blocked(kSmall, Language::French)},
        {"bloque_paysage", blocked(kLandscape, Language::French)},
        {"glisser", swipe(kPhone, Language::French, false)},
        {"glisser_menu", swipe(kPhone, Language::French, true)},
        {"glisser_menu_en", swipe(kPhone, Language::English, true)},
        {"maj_panneau", noticed(kPhone, Language::French, {})},
        {"maj_panneau_marche", noticed(kPhone, Language::French, {kRun})},
        {"maj_pastille", noticed(kPhone, Language::French, {kLogo})},
        {"configs", configs(kPhone, Language::French, 0)},
        {"configs_en", configs(kSmall, Language::English, 0)},
        {"configs_menu", configs(kPhone, Language::French, 1)},
        {"version", version(Language::French, false)},
        {"version_en", version(Language::English, false)},
        {"version_notes", version(Language::French, true)},
        {"maj_menu", noticed(kPhone, Language::French, {kSettings})},
        {"maj_menu_petit_en", noticed(kSmall, Language::English, {kSettings})},
        {"ecran_scinde", plain(kSplit, Language::French, true)},
    };
    for (const Scene& s : scenes) {
        if (argc > 2 && std::string(argv[2]) != s.name) continue;
        s.render(dir + "/" + s.name + ".bmp", dir + "/" + s.name + ".config.txt");
    }
}
