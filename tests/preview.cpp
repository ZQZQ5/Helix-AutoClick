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

// L'appli entière dans une image, avec de quoi la manipuler comme au doigt.
class Stage {
public:
    Stage(const Screen& screen, const Config& config, const std::string& path, bool service = true)
        : screen_(screen), path_(path) {
        saveConfig(config, path);
        app_ = std::make_unique<App>(std::make_unique<testing::NoPlatform>(), std::make_unique<GdiText>(),
                                     path, config.language);
        app_->setHomeInsets(screen.insets);
        app_->setScreen({static_cast<float>(screen.w), static_cast<float>(screen.h)}, {},
                        screen.density);
        app_->setServiceConnected(service);
        settle();
    }
    ~Stage() { std::remove(path_.c_str()); }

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
    std::unique_ptr<App> app_;
};

// Quatre curseurs : d'origine, à couleur surveillée, suiveur teinté, désactivé.
Config sample(Language language) {
    Config config;
    config.language = language;
    config.overlayVisible = true;
    config.cursors.front().position = {0.22f, 0.2f};
    Cursor* color = config.addCursor({0.5f, 0.27f});
    color->color = {ColorRule::Is, 0x22C55E, 12, true};
    Cursor* follower = config.addCursor({0.3f, 0.42f});
    follower->trigger = Trigger::AfterCursor;
    follower->afterCursor = 1;
    follower->afterDelay = {250, Unit::Milliseconds};
    follower->delaySpread = {true, {800, Unit::Milliseconds}};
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
    const Scene scenes[] = {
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
        {"menu_suiveur_en", menu(kPhone, Language::English, 3)},
        {"menu_paysage", menu(kLandscape, Language::French, 0)},
        {"paysage", plain(kLandscape, Language::French, true)},
        {"tablette", plain(kTablet, Language::English, true)},
        {"petit", plain(kSmall, Language::French, true)},
        {"petit_menu", menu(kSmall, Language::French, 2)},
        {"pipette", [](const std::string& file, const std::string& config) {
             Config c = sample(Language::French);
             c.overlayVisible = false;  // Ce que voit la capture : Helix s'est effacé.
             Image shot = Stage(kPhone, c, config).render();
             Layer frozen;
             frozen.assign(shot.px.data(), shot.w, shot.h, static_cast<std::size_t>(shot.w) * 4);
             testing::NoActions silent;
             TextEngine text(std::make_unique<GdiText>());
             PickerView picker(text, silent, [](const Layer& image, Point at) {
                 return colorAt({image.row(0), image.width(), image.height(),
                                 static_cast<std::size_t>(image.width()) * 4},
                                at);
             });
             picker.open(std::move(frozen), {402, 1470});
             const Strings strings(c.language);
             Canvas canvas = shot.canvas();
             picker.draw(canvas, {{static_cast<float>(shot.w), static_cast<float>(shot.h)}, kPhone.density, 1},
                         {true, false, false, true, c, strings});
             shot.save(file);
         }},
        {"pipette_bas", [](const std::string& file, const std::string& config) {
             Config c = sample(Language::English);
             c.overlayVisible = false;  // Ce que voit la capture : Helix s'est effacé.
             Image shot = Stage(kPhone, c, config).render();
             Layer frozen;
             frozen.assign(shot.px.data(), shot.w, shot.h, static_cast<std::size_t>(shot.w) * 4);
             testing::NoActions silent;
             TextEngine text(std::make_unique<GdiText>());
             PickerView picker(text, silent, [](const Layer& image, Point at) {
                 return colorAt({image.row(0), image.width(), image.height(),
                                 static_cast<std::size_t>(image.width()) * 4},
                                at);
             });
             picker.open(std::move(frozen), {905, 2110});
             const Strings strings(c.language);
             Canvas canvas = shot.canvas();
             picker.draw(canvas, {{static_cast<float>(shot.w), static_cast<float>(shot.h)}, kPhone.density, 1},
                         {true, false, false, true, c, strings});
             shot.save(file);
         }},
        {"pipette_paysage", [](const std::string& file, const std::string& config) {
             Config c = sample(Language::French);
             c.overlayVisible = false;  // Ce que voit la capture : Helix s'est effacé.
             Image shot = Stage(kLandscape, c, config).render();
             Layer frozen;
             frozen.assign(shot.px.data(), shot.w, shot.h, static_cast<std::size_t>(shot.w) * 4);
             testing::NoActions silent;
             TextEngine text(std::make_unique<GdiText>());
             PickerView picker(text, silent, [](const Layer& image, Point at) {
                 return colorAt({image.row(0), image.width(), image.height(),
                                 static_cast<std::size_t>(image.width()) * 4},
                                at);
             });
             picker.open(std::move(frozen), {300, 190});
             const Strings strings(c.language);
             Canvas canvas = shot.canvas();
             picker.draw(canvas, {{static_cast<float>(shot.w), static_cast<float>(shot.h)}, kLandscape.density, 1},
                         {true, false, false, true, c, strings});
             shot.save(file);
         }},
        {"ecran_scinde", plain(kSplit, Language::French, true)},
    };
    for (const Scene& s : scenes) {
        if (argc > 2 && std::string(argv[2]) != s.name) continue;
        s.render(dir + "/" + s.name + ".bmp", dir + "/" + s.name + ".config.txt");
    }
}
