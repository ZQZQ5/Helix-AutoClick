// Les textes et les nombres lus à l'écran.

#include "support/check.h"

#include <string>
#include <vector>

#include "core/screen_text.h"
#include "engine/text_watch.h"

using namespace helix;

namespace {

// Des mots de 20 pixels par lettre et 40 de haut, posés à la suite.
void addLine(Words& words, float x, float y, const std::vector<std::string>& texts) {
    const int line = words.empty() ? 0 : words.back().line + 1;
    for (const std::string& text : texts) {
        const float w = 20 * static_cast<float>(text.size());
        words.push_back({text, {x, y, w, 40}, line});
        x += w + 15;
    }
}

double only(std::string_view text) {
    const auto numbers = numbersIn(text);
    return numbers.size() == 1 ? numbers[0].value : -999;
}

bool near(double a, double b) { return std::fabs(a - b) <= 1e-6 * std::max(1.0, std::fabs(b)); }

}  // namespace

TEST(whatReadingMixesUpIsForgotten) {
    CHECK_EQ(essence("Récupérer !"), essence("RECUPERER"));
    CHECK_EQ(essence("NIVEAU 10"), essence("Niveau l0"));
    CHECK_EQ(essence("Œuvre À Çà"), essence("oeuvre a ca"));
    CHECK_EQ(essence("Straße"), essence("STRASSE"));
    CHECK_EQ(essence("×2"), essence("x 2"));
    CHECK_EQ(essence("3,5"), essence("3.5"));
    CHECK(essence("Niveau 2") != essence("Niveau 3"));
    CHECK(essence("Vendre") != essence("Rendre"));
    CHECK(essence("+10") != essence("10"));
    CHECK(essence("3.5") != essence("35"));
    CHECK(essence("1/3") != essence("13"));
    CHECK(essence(" … !? — « » ").empty());
    CHECK(essence("\xFF\xC3").empty());  // Octets égarés.
    CHECK_EQ(essence("Играть"), "Играть");
}

TEST(aTextIsFoundWholeOnly) {
    Words words;
    addLine(words, 100, 900, {"Tout", "récupérer"});
    addLine(words, 100, 500, {"Récupérer", "(3)"});
    addLine(words, 100, 300, {"Récupérera"});
    addLine(words, 100, 1200, {"Niveau", "3", "Acheter"});
    addLine(words, 100, 1500, {"Con", "tinuer"});
    const auto y = [&](std::string_view wanted) {
        const auto box = findText(words, wanted);
        return box ? box->y : -1;
    };
    CHECK_EQ(y("RECUPERER"), 500.f);  // Le plus haut des deux ; « récupérera » n'en est pas un.
    CHECK_EQ(y("tout récupérer"), 900.f);
    CHECK_EQ(y("Continuer"), 1500.f);  // Coupé en deux par la lecture.
    CHECK_EQ(y("Niveau 3"), 1200.f);
    CHECK_EQ(y("Niveau 2"), -1.f);
    CHECK_EQ(y("Récupérer (3) Récupérera"), -1.f);  // Pas d'une ligne à l'autre.
    CHECK_EQ(y("!"), -1.f);
    const auto box = findText(words, "Acheter");
    CHECK(box && box->x == words[7].box.x && box->w == words[7].box.w);  // Seulement ses mots.
    CHECK(!findText({}, "Acheter"));
}

TEST(numbersAsGamesWriteThem) {
    CHECK(near(only("1250"), 1250));
    CHECK(near(only("1 250"), 1250));
    CHECK(near(only("1\u00A0250\u202F000"), 1250000));
    CHECK(near(only("1,250"), 1250));
    CHECK(near(only("1.250.000"), 1250000));
    CHECK(near(only("1'250"), 1250));
    CHECK(near(only("3,5"), 3.5));
    CHECK(near(only("0.125"), 0.125));
    CHECK(near(only("1,234.56"), 1234.56));
    CHECK(near(only("1.2K"), 1200));
    CHECK(near(only("12k"), 12000));
    CHECK(near(only("3,5 M"), 3500000));
    CHECK(near(only("1.250M"), 1250000));
    CHECK(near(only("2 Md"), 2e9));
    CHECK(near(only("1.2m"), 1200000));
    CHECK(near(only("7B"), 7e9));
    CHECK(near(only("5m"), 5));       // Cinq minutes.
    CHECK(near(only("5 min"), 5));
    CHECK(near(only("250 Mines"), 250));
    CHECK(near(only("Or : 1 250 !"), 1250));
    CHECK(near(only("-12"), -12));
    CHECK(near(only("lO5"), 105));    // Lu de travers.
    CHECK(near(only("1O.5K"), 10500));
    CHECK(near(only("lvl5"), 5));
    CHECK(near(only("+80%"), 80));
    CHECK(numbersIn("Bonjour").empty() && numbersIn("").empty() && numbersIn("O l I").empty());
    const auto pair = numbersIn("35/50");
    CHECK(pair.size() == 2 && near(pair[0].value, 35) && near(pair[1].value, 50));
    const auto range = numbersIn("10-20");
    CHECK(range.size() == 2 && near(range[1].value, 20));
    const auto apart = numbersIn("12 34");  // Deux nombres : pas un groupe de trois chiffres.
    CHECK(apart.size() == 2);
    const auto version = numbersIn("1.2.3");
    CHECK(!version.empty() && near(version[0].value, 1.2));
    // Des chiffres sans fin ne font rien déborder.
    CHECK(only(std::string(400, '9')) > 1e300);
}

TEST(linesAndTheirParts) {
    Words words;
    addLine(words, 0, 0, {"Or", ":", "1", "250", "000", "Niveau", "3"});
    addLine(words, 0, 100, {"—", "!"});
    const auto lines = linesOf(words);
    CHECK_EQ(lines.size(), 1u);  // Une ligne de signes ne se cherche pas.
    CHECK_EQ(lines[0].whole.text, "Or : 1 250 000 Niveau 3");
    std::string parts;
    for (const Piece& part : lines[0].parts) parts += part.text + '|';
    CHECK_EQ(parts, "Or|1 250 000|Niveau|3|");
    CHECK_EQ(lines[0].parts[1].box.x, words[2].box.x);
    CHECK_EQ(lines[0].parts[1].box.right(), words[4].box.right());
    CHECK(linesOf({}).empty());
}

// La lecture colle souvent les deux.
TEST(aLabelIsSplitFromItsValue) {
    Words words;
    addLine(words, 100, 0, {"Or:1312"});
    addLine(words, 100, 100, {"Récupérer(3)"});
    addLine(words, 100, 200, {"12:30"});
    addLine(words, 100, 300, {"x2", "lvl5"});
    const auto lines = linesOf(words);
    CHECK_EQ(lines.size(), 4u);
    CHECK_EQ(lines[0].whole.text, "Or: 1312");
    CHECK(lines[0].whole.box == words[0].box);
    CHECK_EQ(lines[0].parts.size(), 2u);
    CHECK_EQ(lines[0].parts[1].text, "1312");
    CHECK(lines[0].parts[1].box.x > 140 && lines[0].parts[1].box.right() == words[0].box.right());
    CHECK(near(numberAt(words, lines[0].parts[1].box).value_or(0), 1312));
    CHECK(near(numberAt(words, lines[0].whole.box).value_or(0), 1312));
    CHECK_EQ(lines[1].parts.size(), 2u);
    CHECK_EQ(lines[2].parts.size(), 1u);
    CHECK_EQ(lines[3].parts.size(), 2u);
    // Trouvés séparés ou collés, d'une lecture à l'autre.
    CHECK(findText(words, "Récupérer") && findText(words, "Or") && findText(words, "Or : 1312"));
    CHECK(findText(words, "12:30") && !findText(words, "12") && !findText(words, "lvl"));
}

TEST(countersAreRecognised) {
    for (const char* text : {"1 250", "Or : 1 250", "Or: 1312", "1.2K", "= 5", "Pièces d'or : 12"}) {
        CHECK(isCounter(text));
    }
    for (const char* text : {"Niveau 5", "3 coffres", "Récupérer (3)", "35/50", "Acheter", "", "x2"}) {
        CHECK(!isCounter(text));
    }
}

TEST(aNumberIsReadWhereItWas) {
    const Rect zone{400, 500, 60, 40};  // « 950 ».
    Words words;
    addLine(words, 380, 502, {"1", "250"});  // Il a grandi.
    addLine(words, 400, 700, {"77"});
    CHECK(near(numberAt(words, zone).value_or(0), 1250));
    Words beside;
    addLine(beside, 480, 500, {"42"});  // Un voisin, qui ne touche pas la zone.
    CHECK(!numberAt(beside, zone));
    Words label;
    addLine(label, 300, 500, {"Or", ":", "9", "/", "50"});
    CHECK(near(numberAt(label, {300, 500, 200, 40}).value_or(0), 9));  // Le premier des deux.
    Words word;
    addLine(word, 400, 500, {"Max"});
    CHECK(!numberAt(word, zone));
}

TEST(onlyWhatIsNeededIsRead) {
    const Size screen{1080, 2400};
    ClickPlan plan(2);
    plan[0].id = 1;
    plan[0].watch.rule = ScreenRule::Is;
    plan[0].watch.target = Target::Text;
    TextWatch watch;
    watch.setPlan(plan, screen, {});
    CHECK(!watch.active() && !watch.area(screen));  // Aucun texte choisi.

    plan[0].watch.text = "950";
    plan[0].watch.readsNumber = true;
    plan[0].watch.zone = {0.5f, 0.5f, 0.05f, 0.02f};
    watch.setPlan(plan, screen, {});
    const auto area = watch.area(screen);
    CHECK(area && area->x < 540 && area->right() > 594 && area->y < 1200 && area->bottom() > 1248);
    CHECK(area->w < 500 && area->h < 200);  // Loin de tout l'écran.
    CHECK(area->x == std::floor(area->x) && area->w == std::floor(area->w));
    CHECK(!watch.area({2400, 1080}));  // L'écran a tourné.
    Words words;
    addLine(words, 540, 1204, {"1", "000"});
    auto samples = watch.sample(words, screen);
    CHECK(samples.size() == 1 && samples[0].cursorId == 1 && near(samples[0].number.value_or(0), 1000));
    CHECK(watch.sample(words, {2400, 1080}).empty());

    // Un nombre tout au bord reste dans l'écran.
    for (const Rect edge : {Rect{0, 0, 30, 20}, Rect{1050, 2380, 30, 20}}) {
        const Rect room = roomAround(edge, screen);
        CHECK(room.x >= 0 && room.y >= 0 && room.right() <= 1080 && room.bottom() <= 2400);
        CHECK(room.w >= 32 && room.h >= 32);
    }

    // Un texte peut être partout.
    plan[1] = plan[0];
    plan[1].id = 2;
    plan[1].watch.readsNumber = false;
    plan[1].watch.text = "Acheter";
    watch.setPlan(plan, screen, {});
    CHECK(watch.area(screen) == (Rect{0, 0, 1080, 2400}));
    addLine(words, 100, 300, {"Acheter"});
    samples = watch.sample(words, screen);
    CHECK_EQ(samples.size(), 2u);
    CHECK(samples[1].score == 1 && samples[1].at == (Point{170, 320}));
    watch.setPlan(plan, screen, {150, 310, 100, 100});  // Sous le panneau de Helix.
    CHECK_EQ(watch.sample(words, screen)[1].score, 0.f);
}

HELIX_TEST_MAIN()
