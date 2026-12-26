// La recherche d'image : retrouver un morceau d'écran, et ne pas le confondre avec un autre.

#include "support/check.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "core/picture.h"
#include "engine/image_search.h"
#include "engine/image_watch.h"

using namespace helix;

namespace {

constexpr int kWidth = 1080;
constexpr int kHeight = 2460;

std::uint32_t rgba(int r, int g, int b) {
    const auto byte = [](int v) { return static_cast<std::uint32_t>(std::clamp(v, 0, 255)); };
    return 0xFF000000u | byte(b) << 16 | byte(g) << 8 | byte(r);
}

// Un faux écran de jeu : un décor chargé, et des boutons.
struct Scene {
    int width = kWidth;
    int height = kHeight;
    std::vector<std::uint32_t> pixels;

    explicit Scene(unsigned seed = 1, int w = kWidth, int h = kHeight)
        : width(w), height(h), pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {
        std::minstd_rand random(seed);
        fill(0, 0, width, height, 30, 60, 40);
        for (int i = 0; i < 260; ++i) {
            const int x = static_cast<int>(random() % static_cast<unsigned>(width));
            const int y = static_cast<int>(random() % static_cast<unsigned>(height));
            fill(x, y, 20 + static_cast<int>(random() % 160), 20 + static_cast<int>(random() % 160),
                 static_cast<int>(random() % 256), static_cast<int>(random() % 256),
                 static_cast<int>(random() % 256));
        }
    }
    void fill(int x0, int y0, int w, int h, int r, int g, int b) {
        for (int y = std::max(0, y0); y < std::min(height, y0 + h); ++y) {
            for (int x = std::max(0, x0); x < std::min(width, x0 + w); ++x) at(x, y) = rgba(r, g, b);
        }
    }
    std::uint32_t& at(int x, int y) {
        return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                      static_cast<std::size_t>(x)];
    }
    // Un bouton de jeu : fond, bord, et des « lettres » qui dépendent de `word`.
    void button(int x, int y, int w, int h, int r, int g, int b, unsigned word) {
        fill(x, y, w, h, r / 2, g / 2, b / 2);
        fill(x + 5, y + 5, w - 10, h - 10, r, g, b);
        std::minstd_rand random(word * 7919 + 13);
        for (int letter = 0; letter < 7; ++letter) {
            const int left = x + w / 5 + letter * w / 12;
            for (int bar = 0; bar < 3; ++bar) {
                const bool flat = random() % 2 == 0;
                const int dx = static_cast<int>(random() % static_cast<unsigned>(std::max(1, w / 24)));
                const int dy = static_cast<int>(random() % static_cast<unsigned>(std::max(1, h / 3)));
                fill(left + dx, y + h / 3 + dy, flat ? w / 18 : 5, flat ? 5 : h / 4, 250, 250, 245);
            }
        }
    }
    void noise(int amount, unsigned seed) {
        std::minstd_rand random(seed);
        const auto shake = [&](std::uint32_t v) {
            return static_cast<int>(v & 0xFF) +
                   static_cast<int>(random() % static_cast<unsigned>(2 * amount + 1)) - amount;
        };
        for (std::uint32_t& p : pixels) p = rgba(shake(p), shake(p >> 8), shake(p >> 16));
    }
    Picture cut(int x, int y, int w, int h) {
        Picture out{w, h, {}};
        for (int row = 0; row < h; ++row) {
            for (int column = 0; column < w; ++column) out.pixels.push_back(at(x + column, y + row));
        }
        return out;
    }
    ScreenImage image() const {
        return {pixels.data(), width, height, static_cast<std::size_t>(width) * 4};
    }
    std::optional<Match> find(const Picture& picture) const {
        return findPicture(Pyramid(pixels.data(), width, height, static_cast<std::size_t>(width) * 4),
                           Pattern(picture));
    }
};

}  // namespace

TEST(foundWhereverItMoves) {
    Scene home;
    home.button(400, 1800, 280, 110, 240, 150, 30, 1);
    const Picture wanted = home.cut(400, 1800, 280, 110);
    std::minstd_rand random(5);
    for (int i = 0; i < 12; ++i) {
        // Un autre décor, une autre place, au pixel près.
        Scene scene(100 + static_cast<unsigned>(i));
        const int x = static_cast<int>(random() % (kWidth - 280));
        const int y = static_cast<int>(random() % (kHeight - 110));
        scene.button(x, y, 280, 110, 240, 150, 30, 1);
        const auto match = scene.find(wanted);
        CHECK(match.has_value());
        CHECK_EQ(match->x, x);
        CHECK_EQ(match->y, y);
        CHECK(match->score > 0.99f);
    }
}

TEST(everySizeOfPicture) {
    for (const Size size : {Size{24, 24}, Size{40, 40}, Size{64, 30}, Size{150, 60}, Size{500, 240},
                            Size{1000, 600}}) {
        const int w = static_cast<int>(size.w);
        const int h = static_cast<int>(size.h);
        Scene scene(9);
        scene.button(37, 1203, w, h, 60, 140, 250, 3);
        const auto match = scene.find(scene.cut(37, 1203, w, h));
        CHECK(match.has_value());
        CHECK_EQ(match->x, 37);
        CHECK_EQ(match->y, 1203);
        CHECK(match->score > 0.99f);
    }
}

// Les plus petites sont les plus faciles à manquer : beaucoup d'essais, dans des décors chargés.
TEST(smallPicturesAreNotMissed) {
    int missed = 0;
    std::minstd_rand random(21);
    for (int i = 0; i < 60; ++i) {
        const int side = 24 + static_cast<int>(random() % 40);
        Scene home(500 + static_cast<unsigned>(i), 700, 1200);
        home.button(100, 100, side, side, 200, 160, 60, static_cast<unsigned>(i));
        const Picture wanted = home.cut(100, 100, side, side);
        Scene scene(900 + static_cast<unsigned>(i), 700, 1200);
        const int x = static_cast<int>(random() % static_cast<unsigned>(700 - side));
        const int y = static_cast<int>(random() % static_cast<unsigned>(1200 - side));
        scene.button(x, y, side, side, 200, 160, 60, static_cast<unsigned>(i));
        scene.noise(4, static_cast<unsigned>(i));
        const auto match = scene.find(wanted);
        if (!match || match->x != x || match->y != y || match->score < 0.9f) ++missed;
    }
    std::printf("petites images manquees : %d sur 60\n", missed);
    CHECK_EQ(missed, 0);
}

TEST(smallChangesAreForgiven) {
    Scene scene(3);
    scene.button(300, 700, 260, 100, 220, 60, 90, 2);
    const Picture wanted = scene.cut(300, 700, 260, 100);
    Scene noisy = scene;
    noisy.noise(8, 4);  // Une compression, un dégradé animé.
    auto match = noisy.find(wanted);
    CHECK(match && match->x == 300 && match->y == 700 && match->score > 0.93f);
    // Une pastille de notification dans un coin.
    Scene badge = scene;
    badge.fill(538, 696, 26, 26, 230, 30, 30);
    match = badge.find(wanted);
    CHECK(match && match->x == 300 && match->y == 700 && match->score > 0.9f);
}

// Un cadre un peu large prend du décor, qui n'est plus le même une fois le bouton ailleurs.
TEST(aLooseFrameStillWorks) {
    std::minstd_rand random(77);
    int missed = 0;
    int confused = 0;
    float weakest = 1;
    float closest = 0;
    for (int i = 0; i < 60; ++i) {
        const auto word = static_cast<unsigned>(i);
        const int w = 90 + static_cast<int>(random() % 350);
        const int h = 60 + static_cast<int>(random() % 100);
        const int margin = 2 + static_cast<int>(random() % static_cast<unsigned>(h / 6));
        Scene home(300 + word, 800, 1400);
        home.button(200, 300, w, h, 240, 160, 48, word);
        const Picture wanted = home.cut(200 - margin, 300 - margin, w + 2 * margin, h + 2 * margin);
        Scene scene(700 + word, 800, 1400);
        const int x = 40 + static_cast<int>(random() % static_cast<unsigned>(720 - w));
        const int y = 40 + static_cast<int>(random() % 700);
        scene.button(60, 1150, w, h, 240, 160, 48, word + 1000);  // Même forme, autre mot.
        const float other = scene.find(wanted)->score;
        closest = std::max(closest, other);
        if (other >= 0.9f) ++confused;
        scene.button(x, y, w, h, 240, 160, 48, word);
        const auto match = scene.find(wanted);
        weakest = std::min(weakest, match->score);
        if (match->x != x - margin || match->y != y - margin || match->score < 0.9f) ++missed;
    }
    std::printf("cadre large : %d manquees, %d confondues sur 60 ; %.2f au pire, %.2f au plus proche\n",
                missed, confused, static_cast<double>(weakest), static_cast<double>(closest));
    CHECK_EQ(missed, 0);
    CHECK_EQ(confused, 0);
}

// Une case vide n'a que son bord : son cœur ressemblerait à tous les aplats.
TEST(aPlainHeartIsNotEnough) {
    Scene box(5);
    box.fill(300, 300, 90, 90, 240, 240, 240);
    box.fill(306, 306, 78, 78, 30, 30, 34);
    const Picture wanted = box.cut(300, 300, 90, 90);
    Scene flat(5);
    flat.fill(200, 200, 400, 400, 30, 30, 34);
    CHECK(flat.find(wanted)->score < 0.6f);
}

TEST(aLookalikeIsNotTheSame) {
    Scene scene(3);
    scene.button(300, 700, 260, 100, 220, 60, 90, 2);
    const Picture wanted = scene.cut(300, 700, 260, 100);
    // Rien du tout, puis le même bouton avec un autre mot, une autre couleur, ou éteint.
    CHECK(Scene(3).find(wanted)->score < 0.75f);
    Scene word(3);
    word.button(300, 700, 260, 100, 220, 60, 90, 77);
    CHECK(word.find(wanted)->score < 0.88f);
    Scene color(3);
    color.button(300, 700, 260, 100, 90, 60, 220, 2);
    CHECK(color.find(wanted)->score < 0.8f);
    Scene off(3);
    off.button(300, 700, 260, 100, 110, 100, 105, 2);
    CHECK(off.find(wanted)->score < 0.85f);
}

TEST(plainColorsCanBeSought) {
    Scene scene(6);
    scene.fill(200, 400, 300, 300, 226, 214, 187);
    const Picture wanted = scene.cut(250, 450, 80, 80);
    const auto match = scene.find(wanted);
    CHECK(match && match->score > 0.99f);
    CHECK(match->x >= 200 && match->x <= 420 && match->y >= 400 && match->y <= 620);
}

TEST(identicalButtonsAreTakenFromTheTop) {
    Scene scene(8);
    for (const int y : {600, 900, 1200}) scene.button(500, y, 240, 90, 30, 170, 90, 4);
    const Picture wanted = scene.cut(500, 900, 240, 90);
    CHECK_EQ(scene.find(wanted)->y, 600);
    scene.fill(480, 580, 300, 140, 20, 20, 20);  // Le premier a disparu.
    CHECK_EQ(scene.find(wanted)->y, 900);

    // Une longue liste, aux écarts irréguliers.
    Scene list(8);
    for (int i = 0; i < 9; ++i) list.button(500 + i, 300 + i * 213, 240, 90, 30, 170, 90, 4);
    for (int i = 0; i < 9; ++i) {
        CHECK_EQ(list.find(wanted)->y, 300 + i * 213);
        list.fill(480, 290 + i * 213, 300, 110, 20, 20, 20);
    }
}

TEST(edgesAndTinyScreens) {
    Scene scene(2);
    scene.button(0, 0, 200, 80, 200, 200, 40, 5);
    scene.button(kWidth - 200, kHeight - 80, 200, 80, 40, 200, 200, 6);
    CHECK_EQ(scene.find(scene.cut(0, 0, 200, 80))->x, 0);
    const auto last = scene.find(scene.cut(kWidth - 200, kHeight - 80, 200, 80));
    CHECK(last && last->x == kWidth - 200 && last->y == kHeight - 80);
    const Scene small(2, 100, 60);
    CHECK(!small.find(scene.cut(0, 0, 200, 80)));  // Plus grande que l'écran.
}

TEST(picturesSurviveOnDisk) {
    Scene scene(4);
    const Picture picture = scene.cut(10, 20, 130, 70);
    const std::string path = "test_image.tmp";
    CHECK(savePicture(picture, path));
    const auto read = loadPicture(path);
    CHECK(read && read->width == 130 && read->height == 70 && read->pixels == picture.pixels);
    {
        std::FILE* file = std::fopen(path.c_str(), "wb");
        std::fputs("HXI1 abime", file);
        std::fclose(file);
    }
    CHECK(!loadPicture(path));
    std::remove(path.c_str());
    CHECK(!loadPicture(path));
}

TEST(theWatchTellsWhereToClick) {
    Scene scene(11);
    scene.button(600, 300, 200, 100, 250, 200, 20, 8);
    const Picture wanted = scene.cut(600, 300, 200, 100);
    const auto find = [&](int id) { return id == 1 ? &wanted : nullptr; };
    ClickPlan plan(3);
    for (int i = 0; i < 3; ++i) {
        plan[static_cast<std::size_t>(i)].id = i + 1;
        plan[static_cast<std::size_t>(i)].watch.rule = ScreenRule::Is;
        plan[static_cast<std::size_t>(i)].watch.target = Target::Image;
    }
    plan[0].watch.image = 1;
    plan[0].watch.clickAt = {0.25f, 0.5f};
    plan[1].watch.image = 2;               // Perdue.
    plan[2].watch.target = Target::Color;  // Une couleur : pas pour nous.
    const Size screen{kWidth, kHeight};
    ImageWatch watch;
    CHECK(!watch.active());
    watch.setPlan(plan, screen, {}, find);
    CHECK(watch.active());
    auto samples = watch.sample(scene.image());
    CHECK_EQ(samples.size(), 1u);
    CHECK_EQ(samples[0].cursorId, 1);
    CHECK_EQ(samples[0].at.x, 650.f);
    CHECK_EQ(samples[0].at.y, 350.f);
    CHECK(samples[0].score > 0.99f);
    // Le panneau de Helix est dessus : ne pas cliquer.
    watch.setPlan(plan, screen, {640, 340, 100, 100}, find);
    CHECK_EQ(watch.sample(scene.image())[0].score, 0.f);
    // Une image d'avant une rotation.
    watch.setPlan(plan, {kHeight, kWidth}, {}, find);
    CHECK(watch.sample(scene.image()).empty());
}

TEST(searchingIsFast) {
    Scene scene(12);
    scene.button(700, 2000, 260, 100, 90, 90, 240, 9);
    struct Case {
        int w, h;
    };
    for (const Case c : {Case{260, 100}, Case{48, 48}, Case{30, 30}, Case{800, 500}}) {
        const Pattern pattern(scene.cut(std::min(700 - c.w / 4, kWidth - c.w), 2000 - c.h / 4, c.w, c.h));
        const auto start = std::chrono::steady_clock::now();
        const Pyramid pyramid(scene.pixels.data(), kWidth, kHeight, kWidth * 4);
        const auto middle = std::chrono::steady_clock::now();
        const auto match = findPicture(pyramid, pattern);
        const auto end = std::chrono::steady_clock::now();
        CHECK(match && match->score > 0.99f);
        const auto ms = [](auto d) { return std::chrono::duration<double, std::milli>(d).count(); };
        std::printf("recherche %dx%d : %.0f ms de preparation, %.0f ms de recherche\n", c.w, c.h,
                    ms(middle - start), ms(end - middle));
    }
}

HELIX_TEST_MAIN()
