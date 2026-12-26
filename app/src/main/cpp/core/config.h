#pragma once

#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

#include "core/duration.h"
#include "core/geometry.h"
#include "core/version.h"

// Tout ce que l'utilisateur peut régler. Données pures : ni Android, ni dessin, ni thread.
// Pour ajouter un réglage ou une condition, suivre les recettes de docs/ARCHITECTURE.md.
// Les constantes kLast… servent à relire le fichier : les tenir à jour avec leur énumération,
// sinon une nouvelle valeur serait oubliée au redémarrage.
namespace helix {

enum class Language { French = 0, English = 1 };
inline constexpr Language kLastLanguage = Language::English;

// Ce qui déclenche les clics d'un curseur.
enum class Trigger {
    Interval = 0,     // À son rythme.
    After = 1,     // Un clic chaque fois qu'un autre curseur vient de cliquer.
    Before = 2,    // Un clic chaque fois qu'un autre va cliquer, et juste avant lui.
    Scenario = 3,  // Seulement quand un scénario le fait cliquer.
};
inline constexpr Trigger kLastTrigger = Trigger::Scenario;

enum class ScreenRule {
    Off = 0,
    Is = 1,     // Ne clique que si la couleur, ou l'image, est là.
    IsNot = 2,  // Ne clique que si elle n'y est pas.
};
inline constexpr ScreenRule kLastScreenRule = ScreenRule::IsNot;

// Comment le clic arrive dans l'appli visée.
enum class ClickMethod {
    Finger = 0,  // Un doigt simulé : marche partout, mais partage l'écran avec l'utilisateur.
    Direct = 1,  // Demande au bouton de s'activer, sans toucher l'écran. Doigt simulé en repli,
                 // là où l'appli n'expose aucun bouton (la plupart des jeux).
};
inline constexpr ClickMethod kLastClickMethod = ClickMethod::Direct;

// Ce que fait le doigt une fois posé.
enum class Motion {
    Tap = 0,
    Swipe = 1,  // Glisse jusqu'à Cursor::swipeTo(). Toujours au doigt simulé.
};
inline constexpr Motion kLastMotion = Motion::Swipe;

// Les outils de Helix, dans l'ordre où l'écran principal les montre.
enum class Tool { Clicker, Recorder, Capture };
inline constexpr std::array kTools{Tool::Clicker, Tool::Recorder, Tool::Capture};

// Ceux que l'utilisateur a allumés. Chacun a son bouton dans le panneau.
struct Tools {
    bool clicker = true;
    bool capture = true;
    bool recorder = true;

    bool& operator[](Tool tool) {
        return tool == Tool::Capture ? capture : tool == Tool::Recorder ? recorder : clicker;
    }
    bool uses(Tool tool) const { return Tools(*this)[tool]; }

    friend bool operator==(const Tools&, const Tools&) = default;
};

// Le son d'une vidéo de l'écran.
enum class Sound {
    None = 0,
    Apps = 1,        // Ce que jouent les applis, sans passer par le micro.
    Microphone = 2,
};
inline constexpr Sound kLastSound = Sound::Microphone;

inline constexpr int kBestVideo = 2;
struct Recording {
    int quality = kBestVideo;  // 0 légère, 1 normale, 2 au mieux : voir core/video_plan.h.
    bool smooth = true;  // 60 images par seconde au lieu de 30.
    Sound sound = Sound::None;

    friend bool operator==(const Recording&, const Recording&) = default;
};

// Ce qu'un curseur attend à l'écran.
enum class Target {
    Color = 0,  // Une couleur, sous le curseur.
    Image = 1,  // Une image, où qu'elle soit : le clic se fait dessus.
    Text = 2,   // Un texte, de même ; ou un nombre, lu toujours au même endroit.
};
inline constexpr Target kLastTarget = Target::Text;

// Condition sur ce que montre l'écran.
struct ScreenCondition {
    ScreenRule rule = ScreenRule::Off;
    std::uint32_t rgb = 0;  // 0xRRGGBB
    int tolerance = 10;     // En pourcent ; 0 = couleur exacte.
    // Regarder de nouveau l'écran avant chaque clic. Sinon, une vérification récente suffit :
    // plus rapide, mais quelques clics peuvent partir juste après un changement de couleur.
    bool recheck = true;
    // Faux tant que `rgb` n'a été ni choisi ni lu : l'appli prend alors d'elle-même la couleur
    // sous le curseur, plutôt que de surveiller un noir que personne n'a demandé.
    bool chosen = false;
    // Une fois le nombre de clics atteint, regarder l'écran et recommencer si la condition est
    // encore remplie. Sinon, ce nombre est un total, et le curseur s'arrête pour de bon.
    bool again = true;
    // Après un clic, le temps laissé à l'appli pour réagir avant de regarder de nouveau l'écran. Un
    // bouton met souvent quelques dixièmes de seconde à disparaître : vu trop tôt, il serait cliqué
    // une seconde fois.
    Duration settle{500, Unit::Milliseconds};

    Target target = Target::Color;
    int image = 0;        // Numéro de l'image à chercher ; 0 = pas encore choisie.
    int likeness = 90;    // Ressemblance demandée, en pourcent.
    Point clickAt{0.5f, 0.5f};  // Où cliquer sur l'image, en fraction de sa taille.

    std::string text;          // Le texte choisi, tel qu'il a été lu ; vide = pas encore choisi.
    // Comparer son nombre plutôt que le chercher : au moins `limit` si la règle est Is, au plus sinon.
    // Le clic reste alors sous le curseur.
    bool readsNumber = false;
    std::int64_t limit = 0;
    Rect zone{};               // Où ce texte se trouvait, en fraction de l'écran.

    // Où regarder la couleur, pour la condition d'un scénario. Un curseur la regarde sous lui.
    Point spot{0.5f, 0.5f};

    bool active() const { return rule != ScreenRule::Off; }
    bool seeksImage() const { return active() && target == Target::Image; }
    bool seeksText() const { return active() && target == Target::Text; }
    // Le clic suit l'image ou le texte. Attendre qu'ils partent laisse le clic sous le curseur.
    bool clicksOnTarget() const {
        return rule == ScreenRule::Is && (seeksImage() || (seeksText() && !readsNumber));
    }
    // Un relevé de l'écran fait pour l'une vaut encore pour l'autre.
    bool seeksSameAs(const ScreenCondition& other) const {
        return target == other.target && image == other.image && clickAt == other.clickAt &&
               text == other.text && readsNumber == other.readsNumber && zone == other.zone &&
               spot == other.spot;
    }
    void choose(std::uint32_t color) {
        rgb = color;
        chosen = true;
    }

    friend bool operator==(const ScreenCondition&, const ScreenCondition&) = default;
};

// Désigne une condition, là où elle se trouve : celle d'un curseur, ou une de celles d'un scénario. C'est
// aussi à elle que revient ce que l'utilisateur choisit sur l'écran figé.
struct ConditionRef {
    static constexpr int kNew = -1;

    int cursor = 0;    // kNew : un curseur à créer ; dans un scénario, il en devient une action.
    int scenario = 0;
    int index = 0;     // Dans le scénario. kNew : une condition à ajouter.

    static ConditionRef ofCursor(int id) { return {id, 0, 0}; }
    bool creates() const { return cursor == kNew || index == kNew; }

    friend bool operator==(const ConditionRef&, const ConditionRef&) = default;
};

// Une action d'un scénario.
enum class StepKind {
    ClickTarget = 0,  // Cliquer sur l'image ou le texte que ses conditions ont trouvé.
    Cursor = 1,       // Faire cliquer un curseur, avec tous ses réglages.
    Wait = 2,
    Screenshot = 3,
    Notify = 4,       // Prévenir l'utilisateur.
    Stop = 5,         // Arrêter l'autoclick.
};
inline constexpr StepKind kLastStepKind = StepKind::Stop;

struct Step {
    StepKind kind = StepKind::Wait;
    int cursor = 0;          // Identifiant, pour Cursor.
    std::int64_t times = 1;  // Nombre de clics, au rythme du curseur.
    // Wait : sa durée. Cursor : le temps laissé à ce que ce curseur attend à l'écran, s'il attend
    // quelque chose ; au-delà, le scénario s'arrête là. 0 : sans limite.
    Duration wait{1'000, Unit::Seconds};

    bool clicks() const { return kind == StepKind::ClickTarget || kind == StepKind::Cursor; }

    friend bool operator==(const Step&, const Step&) = default;
};
inline constexpr Duration kDefaultPatience{10'000, Unit::Seconds};

enum class MatchKind {
    All = 0,
    Any = 1,
};
inline constexpr MatchKind kLastMatch = MatchKind::Any;

// Si l'écran montre ceci, faire cela. Un seul scénario joue à la fois : le premier, dans l'ordre, dont
// les conditions sont remplies.
struct Scenario {
    int id = 0;
    bool enabled = true;
    std::vector<ScreenCondition> conditions;  // Vide : toujours remplies.
    MatchKind match = MatchKind::All;
    std::vector<Step> steps;
    bool eachTime = false;  // Une fois joué, attendre que ce ne soit plus le cas avant de rejouer.
    // Après la dernière action, avant de regarder de nouveau l'écran.
    Duration rest{500, Unit::Milliseconds};
    std::int64_t limit = 0;  // Nombre de fois ; 0 = sans fin.

    // La première image, ou le premier texte, sur lequel cliquer ; -1 s'il n'y en a pas.
    int target() const;

    friend bool operator==(const Scenario&, const Scenario&) = default;
};
inline constexpr std::size_t kMaxScenarios = 20;
inline constexpr std::size_t kMaxConditions = 6;
inline constexpr std::size_t kMaxSteps = 30;

// Rend une attente imprévisible : tirée au hasard entre sa valeur et `upTo`, à chaque clic.
// L'ordre des deux bornes n'a pas d'importance.
struct Spread {
    bool on = false;
    Duration upTo{0, Unit::Milliseconds};

    friend bool operator==(const Spread&, const Spread&) = default;
};

struct Timing {
    Duration interval{100, Unit::Milliseconds};  // 0 = aussi vite que le système l'accepte.
    Duration press{0, Unit::Milliseconds};       // 0 = choisie d'après l'intervalle.
    std::int64_t clickLimit = 0;           // Par curseur ; 0 = sans fin.
    Spread intervalSpread{};

    // En millisecondes.
    std::int64_t averageInterval() const {
        return intervalSpread.on ? (interval.ms + intervalSpread.upTo.ms) / 2 : interval.ms;
    }

    friend bool operator==(const Timing&, const Timing&) = default;
};

struct Cursor {
    int id = 0;              // Stable et unique ; ce que l'utilisateur voit est numberOf().
    Point position{0.5f, 0.45f};  // Fraction de l'écran, valable après rotation.
    bool enabled = true;

    bool ownTiming = false;  // Sinon le curseur suit Config::timing.
    Timing timing{};

    Trigger trigger = Trigger::Interval;
    int linkedTo = 0;  // L'autre curseur, si `trigger` en demande un.
    Duration linkDelay{0, Unit::Milliseconds};
    Spread linkSpread{};  // `linkDelay` : entre les deux clics, quel que soit l'ordre.

    ScreenCondition watch{};
    ClickMethod method = ClickMethod::Finger;

    Motion motion = Motion::Tap;
    Point swipeBy{0, -0.25f};  // Du départ à l'arrivée, en fraction de l'écran.
    Duration swipeTime{300, Unit::Milliseconds};
    // Doigt posé sans bouger, avant de partir puis avant de se lever. Le tout tient dans kMaxPressMs.
    Duration holdStart{0, Unit::Milliseconds};
    Duration holdEnd{0, Unit::Milliseconds};

    std::uint32_t tint = 0;  // Couleur du curseur, 0xRRGGBB ; 0 = style d'origine.

    // Il clique quand un autre le fait, sans rythme à lui.
    bool linked() const { return trigger == Trigger::After || trigger == Trigger::Before; }
    bool swipes() const { return motion == Motion::Swipe; }
    // Toujours sur l'écran, même si le départ s'approche du bord.
    Point swipeTo() const;
    void setMotion(Motion next);
    // Chaque bout du glissement se déplace sans l'autre. En fraction de l'écran.
    void moveStart(Point to);
    void moveSwipeEnd(Point to);

    // Vrai s'il se comporte autrement que les autres : il a alors un style à part.
    bool customised() const {
        return ownTiming || trigger != Trigger::Interval || watch.active() ||
               method != ClickMethod::Finger || swipes();
    }

    friend bool operator==(const Cursor&, const Cursor&) = default;
};

inline constexpr int kMinLikeness = 50;  // En dessous, n'importe quoi ressemble à n'importe quoi.
inline constexpr int kLossless = 100;
inline constexpr int kMinCaptureQuality = 10;
inline constexpr float kPanelY = 0.37f;
inline constexpr std::size_t kMaxCursors = 30;
inline constexpr int kMinOpacity = 20;
inline constexpr std::int64_t kMaxPressMs = 60'000;  // Limite d'Android pour un geste.
inline constexpr std::int64_t kMinSwipeMs = 20;  // En dessous, les applis voient un appui.
inline constexpr std::int64_t kMaxClickLimit = 999'999;
inline constexpr std::int64_t kMaxNumber = 999'999'999'999;  // Lu à l'écran.

inline constexpr std::size_t kMaxGeneralConfigs = 9;
inline constexpr std::size_t kMaxAppConfigs = 60;

// Ce qui change d'une config à l'autre : où cliquer, et comment.
struct Setup {
    Timing timing;                          // Commun aux curseurs sans rythme à eux.
    std::vector<Cursor> cursors{Cursor{1}};  // Jamais vide ; l'ordre donne le numéro affiché.
    int nextCursorId = 2;

    std::vector<Scenario> scenarios;  // Du premier essayé au dernier.
    int nextScenarioId = 1;
    bool onlyScenarios = false;  // S'il y en a, les curseurs qui cliquent d'eux-mêmes se taisent.

    // Suspendre les doigts simulés quand l'utilisateur touche l'écran, n'importe où. Android ne
    // dit pas quand il lève le doigt : les clics reprennent après ce délai sans nouveau toucher.
    bool pauseOnTouch = false;
    Duration resumeAfter{1'500, Unit::Seconds};

    Cursor* find(int id);
    const Cursor* find(int id) const;
    int numberOf(int id) const;  // 1 pour le premier ; 0 si l'identifiant est inconnu.

    // Renvoie nullptr si kMaxCursors est atteint. Le pointeur ne survit pas à l'ajout suivant.
    Cursor* addCursor(Point position);
    // Le dernier curseur ne se supprime pas. Ceux qui le suivaient reprennent leur rythme.
    bool removeCursor(int id);

    Scenario* findScenario(int id);
    const Scenario* findScenario(int id) const;
    int numberOfScenario(int id) const;  // Comme numberOf().
    Scenario* addScenario();             // nullptr si kMaxScenarios est atteint.
    void removeScenario(int id);
    // Le premier scénario qui fait cliquer ce curseur ; 0 si aucun.
    int scenarioOf(int cursorId) const;
    // Ajoute une action. Un curseur n'écoute alors plus que les scénarios. Faux s'il n'y a plus de place.
    bool addStep(int scenarioId, const Step& step);

    // nullptr si elle n'existe pas, ou pas encore.
    ScreenCondition* find(const ConditionRef& ref);
    const ScreenCondition* find(const ConditionRef& ref) const;

    const Timing& timingOf(const Cursor& cursor) const {
        return cursor.ownTiming ? cursor.timing : timing;
    }
    // Vrai si le rythme commun décrit tous les curseurs actifs.
    bool sharedTimingOnly() const;
    // Faux pour lui-même, un inconnu, un curseur de scénario, ou si cela ferait une boucle (1 attend 2
    // qui attend 1).
    bool canLink(int id, int leader) const;

    friend bool operator==(const Setup&, const Setup&) = default;
};

// Une appli, telle qu'Android la nomme et telle que l'utilisateur la connaît.
struct AppInfo {
    std::string package;
    std::string label;

    friend bool operator==(const AppInfo&, const AppInfo&) = default;
};

// Une config enregistrée : générale, ou propre à une appli.
struct Profile {
    int id = 1;
    AppInfo app;     // Vide pour une config générale.
    bool on = true;  // Se charge à l'ouverture de l'appli.
    Setup setup;     // Reste vide pour la config active : son contenu est dans Config.

    bool general() const { return app.package.empty(); }

    friend bool operator==(const Profile&, const Profile&) = default;
};

// La config active, par ses membres hérités, puis tout ce qui est commun à toutes.
struct Config : Setup {
    // Au moins une générale. L'ordre des générales donne leur numéro.
    std::vector<Profile> profiles{Profile{}};
    int nextProfileId = 2;
    int nextImage = 1;  // Une image ne change jamais : en choisir une autre lui donne un autre numéro.
    int activeProfile = 1;
    int generalProfile = 1;  // Celle des applis qui n'ont pas la leur.

    Language language = Language::French;
    bool checkUpdates = true;    // À l'ouverture de l'écran principal, et en touchant le panneau.
    Version dismissedUpdate{};   // Dernière version annoncée et fermée par la croix.

    Tools tools;
    // En pourcent. À kLossless, chaque pixel est gardé tel quel, en PNG ; en dessous, en JPEG.
    int captureQuality = kLossless;
    Recording recording;

    int panelSize = 1;  // 0 petit, 1 moyen, 2 grand.
    int cursorSize = 1;
    int panelOpacity = 100;  // En pourcent, de kMinOpacity à 100.
    // À droite, sous la première ligne de cartes de l'écran principal : il ne recouvre alors que
    // les places libres.
    bool panelOnRight = true;
    float panelY = kPanelY;  // Haut du panneau, en fraction de la hauteur d'écran.
    bool keepAwake = false;  // Pas de mise en veille tant que le panneau est affiché.
    bool overlayVisible = false;
    bool compact = false;  // Mode mini : pastille seule, curseurs cachés.

    const Profile* findProfile(int id) const;
    Profile* findProfile(int id);
    const Profile* appProfile(const std::string& package) const;
    const Setup& setupOf(const Profile& profile) const {
        return profile.id == activeProfile ? *this : profile.setup;
    }
    std::vector<int> generalProfiles() const;  // Dans l'ordre de leurs numéros.
    bool hasAppProfiles() const;               // Au moins une à charger à l'ouverture.

    // Les images dont une config a encore besoin.
    std::set<int> images() const;

    // La config à utiliser dans cette appli ; `package` vide : ailleurs.
    int profileFor(const std::string& package) const;
    // Range la config active et charge celle-ci. Sans effet si elle est inconnue ou déjà active.
    void activate(int id);
    // Donne à l'appli sa propre config, copie de l'active, ou réveille celle qu'elle a déjà.
    bool enableApp(const AppInfo& app);
    // Une nouvelle générale, copie de celle choisie, qu'elle remplace.
    bool addGeneral();
    // La dernière générale ne se supprime pas.
    bool removeProfile(int id);

    friend bool operator==(const Config&, const Config&) = default;
};

}  // namespace helix
