#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/version.h"

namespace helix {

// Une version publiée sur GitHub.
struct Release {
    Version version;
    std::string notes;  // Journal des modifications, en Markdown.
    std::string url;    // Adresse de l'APK.
    std::int64_t size = 0;  // En octets ; 0 si inconnue.
};

// Une ligne du journal, prête à afficher.
struct NoteLine {
    enum class Kind { Title, Item, Text };
    Kind kind = Kind::Text;
    std::string text;
};

// Garde ce qui se lit dans une petite fenêtre : titres, points de liste, texte.
std::vector<NoteLine> readNotes(const std::string& markdown);

// Où en est la mise à jour. Aucune décision ailleurs : l'écran affiche, Android exécute.
class UpdateFlow {
public:
    enum class Stage {
        None,         // À jour, ou rien de connu.
        Available,    // Une version plus récente existe.
        Downloading,
        Installing,   // Android demande confirmation ou installe.
        Failed,       // À retenter : la version reste proposée.
    };

    // Une recherche demandée par l'utilisateur, qui attend une réponse. Les recherches automatiques
    // restent silencieuses.
    enum class Search { None, Running, UpToDate, Failed };

    explicit UpdateFlow(Version current) : current_(current) {}

    const Version& current() const { return current_; }
    Stage stage() const { return stage_; }
    // Une version plus récente existe, installation en cours ou en échec comprise.
    bool pending() const { return stage_ != Stage::None; }
    const std::optional<Release>& release() const { return release_; }
    // De 0 à 1 ; 0 tant que la taille est inconnue.
    float progress() const { return progress_; }

    Search search() const { return search_; }
    bool beginSearch();  // Faux si une recherche est déjà en cours.
    void searchFailed() { if (search_ == Search::Running) search_ = Search::Failed; }
    // Une réponse d'hier ne dit plus rien d'aujourd'hui.
    void forgetSearch() { if (search_ != Search::Running) search_ = Search::None; }

    // Une version vient d'être lue sur GitHub. Vrai si elle est à proposer.
    bool found(const Release& release);
    // Vrai si la fenêtre doit s'ouvrir : version nouvelle, et pas encore refusée.
    bool shouldAnnounce(const Version& dismissed) const;

    bool start();  // Faux si rien n'est à installer ou si c'est déjà en cours.
    void downloaded(std::int64_t bytes);
    void installing() { if (stage_ == Stage::Downloading) stage_ = Stage::Installing; }
    // Annulé par l'utilisateur ou en échec : on peut recommencer.
    void stopped(bool failed);

private:
    Version current_;
    Stage stage_ = Stage::None;
    Search search_ = Search::None;
    std::optional<Release> release_;
    float progress_ = 0;
};

}  // namespace helix
