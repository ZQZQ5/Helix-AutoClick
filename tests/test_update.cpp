// La mise à jour depuis GitHub : versions, journal des modifications, étapes.

#include "core/changelog.h"
#include "core/update_flow.h"
#include "support/check.h"

using namespace helix;

namespace {

using Stage = UpdateFlow::Stage;

Release release(Version version, std::int64_t size = 1000) {
    return {version, "- Nouveau", "https://exemple/helix.apk", size};
}

}  // namespace

TEST(versionsCompareAsNumbers) {
    CHECK(parseVersion("0.3.0") == (Version{0, 3, 0}));
    CHECK(parseVersion("v0.3") == (Version{0, 3, 0}));
    CHECK(*parseVersion("0.10.0") > *parseVersion("0.9.9"));
    CHECK(*parseVersion("1.0.0") > *parseVersion("0.99.99"));
    for (const char* bad : {"", "v", "3", "0.3.0-beta", "0.3.", "0..3", "1.2.3.4", "abc", "-1.0.0",
                            "0.99999999999999.0", " 0.3.0"}) {
        CHECK(!parseVersion(bad));
    }
    CHECK_EQ(toString({0, 3, 1}), "0.3.1");
}

TEST(notesBecomeReadableLines) {
    const auto lines = readNotes(
        "### Nouveau\r\n- **Clic direct** : active le bouton\n  sans toucher `l'écran`.\n"
        "* Voir le [guide](https://exemple/x)\n\nPhrase seule\ncoupée en deux.\n\n###\n");
    CHECK_EQ(lines.size(), 4u);
    if (lines.size() != 4) return;
    CHECK(lines[0].kind == NoteLine::Kind::Title && lines[0].text == "Nouveau");
    CHECK(lines[1].kind == NoteLine::Kind::Item);
    CHECK_EQ(lines[1].text, "Clic direct : active le bouton sans toucher l'écran.");
    CHECK_EQ(lines[2].text, "Voir le guide");
    CHECK_EQ(lines[3].text, "Phrase seule coupée en deux.");
    CHECK(readNotes("").empty());
    CHECK_EQ(readNotes("[pas un lien").front().text, "[pas un lien");
    std::string endless;
    for (int i = 0; i < 5000; ++i) endless += "- ligne\n";
    CHECK(readNotes(endless).size() <= 60);
}

TEST(notesOfOneVersionOnly) {
    const std::string log = "# Journal\n\n## 0.0.10 — demain\n\n### Nouveau\n- Dix\n\n"
                            "## 0.0.1 — hier\n\nPremière.\n";
    CHECK_EQ(notesOf(log, {0, 0, 10}), "### Nouveau\n- Dix\n\n");
    CHECK_EQ(notesOf(log, {0, 0, 1}), "Première.\n");
    CHECK_EQ(notesOf(log, {0, 0, 2}), "");
    CHECK_EQ(notesOf("", {0, 0, 1}), "");
    CHECK(!readNotes(notesOf(changelog(), {0, 0, 2})).empty());  // Le vrai journal est embarqué.
}

TEST(onlyNewerVersionsAreOffered) {
    UpdateFlow flow({0, 3, 0});
    CHECK(!flow.found(release({0, 3, 0})));
    CHECK(!flow.found(release({0, 2, 9})));
    CHECK(flow.stage() == Stage::None && !flow.shouldAnnounce({}));
    Release noFile = release({0, 4, 0});
    noFile.url.clear();
    CHECK(!flow.found(noFile));  // Publiée, mais l'APK n'y est pas encore.
    CHECK(flow.found(release({0, 4, 0})));
    CHECK(flow.stage() == Stage::Available);
}

TEST(theCrossSilencesOneVersionOnly) {
    UpdateFlow flow({0, 3, 0});
    flow.found(release({0, 4, 0}));
    CHECK(flow.shouldAnnounce({}));
    CHECK(!flow.shouldAnnounce({0, 4, 0}));
    CHECK(flow.stage() == Stage::Available);  // Le bouton de l'accueil, lui, reste.
    flow.found(release({0, 4, 1}));
    CHECK(flow.shouldAnnounce({0, 4, 0}));
}

TEST(downloadThenInstall) {
    UpdateFlow flow({0, 3, 0});
    CHECK(!flow.start());
    flow.found(release({0, 4, 0}, 2000));
    CHECK(flow.start());
    CHECK(!flow.start());  // Un second appui ne relance rien.
    flow.downloaded(500);
    CHECK_EQ(flow.progress(), 0.25f);
    flow.downloaded(9000);
    CHECK_EQ(flow.progress(), 1.f);
    CHECK(!flow.found(release({0, 5, 0})));  // On finit celle en cours.
    CHECK(flow.release()->version == (Version{0, 4, 0}));
    flow.installing();
    CHECK(flow.stage() == Stage::Installing);
}

TEST(refusalsAndFailuresCanBeRetried) {
    UpdateFlow flow({0, 3, 0});
    flow.found(release({0, 4, 0}));
    flow.start();
    flow.stopped(true);
    CHECK(flow.stage() == Stage::Failed);
    CHECK(flow.start());
    flow.installing();
    flow.stopped(false);  // « Annuler » dans la fenêtre d'Android.
    CHECK(flow.stage() == Stage::Available);
    CHECK_EQ(flow.progress(), 0.f);
    flow.stopped(true);  // Réponse en double : sans effet.
    CHECK(flow.stage() == Stage::Available);
    UpdateFlow unknownSize({0, 3, 0});
    unknownSize.found(release({0, 4, 0}, 0));
    unknownSize.start();
    unknownSize.downloaded(500);
    CHECK_EQ(unknownSize.progress(), 0.f);
}

TEST(aSearchAlwaysEndsWithAnAnswer) {
    using Search = UpdateFlow::Search;
    UpdateFlow flow({0, 3, 0});
    flow.searchFailed();  // Une recherche automatique échoue en silence.
    flow.found(release({0, 3, 0}));
    CHECK(flow.search() == Search::None);

    CHECK(flow.beginSearch());
    CHECK(!flow.beginSearch());
    flow.forgetSearch();  // Rouvrir le menu n'interrompt rien.
    CHECK(flow.search() == Search::Running);
    flow.found(release({0, 3, 0}));
    CHECK(flow.search() == Search::UpToDate);
    flow.forgetSearch();
    CHECK(flow.search() == Search::None);

    CHECK(flow.beginSearch());
    flow.searchFailed();
    CHECK(flow.search() == Search::Failed);
    CHECK(flow.beginSearch());
    CHECK(flow.found(release({0, 4, 0})));
    CHECK(flow.search() == Search::None);
    CHECK(flow.pending());
}

HELIX_TEST_MAIN()
