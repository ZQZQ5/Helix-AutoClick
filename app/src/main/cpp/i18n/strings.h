#pragma once

#include <cstdint>
#include <string>

#include "core/config.h"
#include "core/duration.h"

namespace helix {

// Tous les textes affichés par le C++ : X(identifiant, français, anglais).
// Ajouter un texte = une ligne ici. « {} » est remplacé par une valeur.
#define HELIX_TEXTS(X)                                                                            \
    /* Écran principal : titre, mot en bleu, explication */                                       \
    X(UnauthorizedTitle, "Autorisez Helix.", "Allow Helix.")                                      \
    X(UnauthorizedAccent, "Autorisez", "Allow")                                                   \
    X(UnauthorizedLead,                                                                           \
      "Activez Helix dans les réglages d'accessibilité : Android l'exige pour lire et toucher "   \
      "l'écran à votre place.",                                                                   \
      "Turn Helix on in the accessibility settings: Android requires it to read and touch the "   \
      "screen for you.")                                                                          \
    X(HiddenTitle, "Panneau masqué.", "Panel hidden.")                                            \
    X(HiddenAccent, "masqué", "hidden")                                                           \
    X(HiddenLead, "Affichez-le par-dessus vos autres applis.", "Show it over your other apps.")   \
    X(ReadyTitle, "Helix est prêt.", "Helix is ready.")                                           \
    X(ReadyAccent, "prêt", "ready")                                                               \
    X(ReadyLead, "Cliquez, capturez ou filmez l'écran depuis le panneau.",                        \
      "Click, capture or record the screen from the panel.")                                      \
    X(RunningTitle, "Clic en cours.", "Now clicking.")                                            \
    X(RunningAccent, "cours", "clicking")                                                         \
    X(RunningLead, "Masquer le panneau arrête tout.", "Hiding the panel stops everything.")       \
    X(OpenServiceSettings, "Ouvrir les réglages", "Open settings")                                \
    X(AccessDenied, "Accès refusé ?", "Access denied?")                                           \
    X(BlockedTitle, "Débloquez l'accès.", "Unblock access.")                                      \
    X(BlockedAccent, "accès", "access")                                                           \
    /* Une étape par ligne. */                                                                    \
    X(BlockedLead,                                                                                \
      "1. Essayez une fois d'activer Helix, puis fermez le refus.\n"                              \
      "2. Dans la fiche de l'appli, touchez les trois points en haut à droite, puis "             \
      "«\u00A0Autoriser les paramètres restreints\u00A0».\n"                                      \
      "3. Revenez ici, puis ouvrez les réglages pour activer Helix.",                             \
      "1. Try to turn Helix on once, then close the refusal.\n"                                   \
      "2. On the app info page, tap the three dots at the top right, then "                       \
      "“Allow restricted settings”.\n"                                                            \
      "3. Come back here, then open settings to turn Helix on.")                                  \
    X(OpenAppInfo, "Ouvrir la fiche de l'appli", "Open app info")                                 \
    X(Back, "Retour", "Back")                                                                     \
    X(ShowPanel, "Afficher le panneau", "Show panel")                                             \
    /* Menu : page générale */                                                                    \
    X(Settings, "Réglages", "Settings")                                                           \
    /* Outils */                                                                                  \
    X(Tools, "Outils", "Tools")                                                                   \
    X(Clicker, "Autoclick", "Autoclicker")                                                        \
    X(Capture, "Capture d'écran", "Screenshot")                                                   \
    X(Recorder, "Vidéo de l'écran", "Screen recording")                                           \
    X(UseTool, "Utiliser cet outil", "Use this tool")                                             \
    X(ToolNote, "Désactivé, son bouton disparaît du panneau.",                                    \
      "When off, its button leaves the panel.")                                                   \
    X(ClickerOffNote, "Désactivé, les curseurs sont cachés et rien ne clique.",                   \
      "When off, the cursors are hidden and nothing clicks.")                                     \
    /* Sur les cartes de l'écran principal. */                                                    \
    X(InProgress, "En cours", "Running")                                                          \
    X(OnPause, "En pause", "Paused")                                                              \
    X(CaptureShort, "Capture", "Capture")                                                         \
    X(RecorderShort, "Vidéo", "Video")                                                            \
    X(ToolOn, "Activé", "On")                                                                     \
    X(ToolOff, "Éteint", "Off")                                                                   \
    X(NeedsAndroid, "Android {} ou plus", "Android {} or later")                                  \
    X(CaptureNote,                                                                                \
      "À 100 %, chaque pixel est gardé tel quel, en PNG. En dessous, l'image est plus légère, "   \
      "en JPEG. Elle va dans l'album Helix de votre galerie, sans Helix dessus.",                 \
      "At 100%, every pixel is kept as it is, in PNG. Below, the picture is lighter, in JPEG. "   \
      "It goes to the Helix album of your gallery, without Helix on top.")                        \
    X(LosslessValue, "{}, sans perte", "{}, lossless")                                            \
    /* La notif en haut de l'écran */                                                             \
    X(CaptureSaved, "Capture réussie", "Screenshot saved")                                        \
    X(CaptureFailed, "Capture ratée", "Screenshot failed")                                        \
    X(VideoSaved, "Vidéo enregistrée", "Video saved")                                             \
    X(VideoFailed, "Vidéo ratée", "Recording failed")                                             \
    X(InAlbum, "Dans l'album Helix de la galerie", "In the Helix album of your gallery")          \
    X(VideoInAlbum, "{}, dans l'album Helix", "{}, in the Helix album")                           \
    X(NotSaved, "Rien n'a été enregistré. Réessayez.", "Nothing was saved. Try again.")           \
    X(ProtectedNote, "Ce qu'une appli protège, comme celle d'une banque, reste noir.",            \
      "Whatever an app protects, such as a banking app, stays black.")                            \
    X(CaptureNeedsNewerAndroid, "La capture demande Android 11 ou plus récent.",                  \
      "Screenshots need Android 11 or later.")                                                    \
    X(Quality, "Qualité", "Quality")                                                              \
    X(QualityLight, "Légère", "Light")                                                            \
    X(QualityNormal, "Normale", "Normal")                                                         \
    X(QualityHigh, "Max", "Max")                                                                  \
    X(FrameRate, "Images par seconde", "Frames per second")                                       \
    X(SoundLabel, "Son", "Sound")                                                                 \
    X(SoundNone, "Aucun", "None")                                                                 \
    X(SoundApps, "Applis", "Apps")                                                                \
    X(SoundMicrophone, "Micro", "Mic")                                                            \
    X(SoundAppsNote,                                                                              \
      "Le son que jouent les applis, si elles le permettent. Android le range avec le micro, et " \
      "en demandera l'accès.",                                                                    \
      "What the apps play, if they allow it. Android files it under the microphone and will ask " \
      "for that access.")                                                                         \
    X(RecorderNote,                                                                               \
      "Android demande votre accord avant chaque vidéo. Elle va dans l'album Helix de votre "     \
      "galerie. Masquer le panneau l'arrête.",                                                    \
      "Android asks for your consent before each recording. It goes to the Helix album of your "  \
      "gallery. Hiding the panel stops it.")                                                      \
    X(RecorderNeedsNewerAndroid, "La vidéo demande Android 10 ou plus récent.",                   \
      "Recording needs Android 10 or later.")                                                     \
    /* Autoclick */                                                                               \
    X(AllCursors, "Rythme commun", "Shared timing")                                               \
    X(Interval, "Intervalle", "Interval")                                                         \
    X(Random, "Au hasard entre deux valeurs", "Random between two values")                        \
    X(UpTo, "Jusqu'à", "Up to")                                                                   \
    X(PressDuration, "Durée d'appui", "Press duration")                                           \
    X(ClickCount, "Nombre de clics", "Number of clicks")                                          \
    X(Automatic, "Auto", "Auto")                                                                  \
    X(Unlimited, "Illimité", "Unlimited")                                                         \
    X(Cursors, "Curseurs", "Cursors")                                                             \
    X(CursorNumber, "Curseur {}", "Cursor {}")                                                    \
    X(AddCursor, "Ajouter un curseur", "Add a cursor")                                            \
    X(AddImage, "Cliquer sur une image", "Click on a picture")                                    \
    X(AddText, "Cliquer sur un texte", "Click on a text")                                         \
    /* Scénarios */                                                                               \
    X(Scenarios, "Scénarios", "Scenarios")                                                        \
    X(ScenariosNote, "Si l'écran montre ceci, faire cela. Le premier qui convient joue ses actions.", \
      "If the screen shows this, do that. The first one that fits plays its actions.")            \
    X(AddScenario, "Ajouter un scénario", "Add a scenario")                                       \
    X(OnlyScenarios, "Seulement les scénarios", "Scenarios only")                                 \
    X(ScenarioNumber, "Scénario {}", "Scenario {}")                                               \
    X(ScenarioIf, "Si", "If")                                                                     \
    X(NoCondition, "Aucune condition : il joue dès que rien d'autre ne joue.",                    \
      "No condition: it plays whenever nothing else does.")                                       \
    X(MatchLabel, "Il en faut", "Needs")                                                          \
    X(MatchAll, "Toutes", "All of them")                                                          \
    X(MatchAny, "Une seule", "Just one")                                                          \
    X(AddCondition, "Ajouter une condition", "Add a condition")                                   \
    X(ConditionRule, "Vraie", "True")                                                             \
    X(NothingYet, "Rien n'est encore choisi.", "Nothing chosen yet.")                             \
    X(SpotNote, "Regardée toujours au même endroit, celui visé à la pipette.",                    \
      "Always checked at the same spot, the one you aimed at.")                                   \
    X(NumberSpotNote, "Lu toujours au même endroit.", "Always read at the same spot.")            \
    X(DeleteCondition, "Supprimer cette condition", "Delete this condition")                      \
    X(ScenarioThen, "Alors", "Then")                                                              \
    X(NoStep, "Aucune action : ce scénario ne fait rien.", "No action: this scenario does nothing.") \
    X(AddStep, "Ajouter une action", "Add an action")                                             \
    X(StepClickTarget, "Cliquer dessus", "Click on it")                                           \
    X(StepPlace, "Un endroit", "A spot")                                                          \
    X(StepText, "Un texte", "A text")                                                             \
    X(StepImage, "Une image", "A picture")                                                        \
    X(StepCursor, "Un curseur", "A cursor")                                                       \
    X(StepWait, "Attendre", "Wait")                                                               \
    X(StepNotify, "Me prévenir", "Tell me")                                                       \
    X(StepStop, "Tout arrêter", "Stop it all")                                                    \
    X(HintStepWait, "Avant l'action suivante", "Before the next action")                          \
    X(HintStepTimes, "Au rythme de ce curseur", "At this cursor's pace")                          \
    X(ClickTargetNote, "Sur la première image ou le premier texte trouvé par les conditions.",    \
      "On the first picture or text the conditions found.")                                       \
    X(ScreenshotNote, "L'image va dans la galerie.", "The picture goes to your gallery.")         \
    X(NotifyNote, "Une notif en haut de l'écran, et une vibration.",                              \
      "A banner at the top of the screen, and a buzz.")                                           \
    X(StopNote, "L'autoclick s'arrête, comme avec le bouton du panneau.",                         \
      "The autoclicker stops, as with the panel button.")                                         \
    X(PickCursorNote, "Ensuite, il ne cliquera plus que dans ses scénarios.",                     \
      "From then on, it only clicks in its scenarios.")                                           \
    X(CursorSettings, "Réglages de ce curseur", "This cursor's settings")                         \
    X(StepCursorNote, "Glissez-le à l'écran pour le placer.", "Drag it on the screen to place it.") \
    X(Patience, "Attendre au plus", "Wait at most")                                               \
    X(HintPatience, "0 : sans limite", "0: no limit")                                             \
    X(PatienceNote, "Si ce qu'il cherche n'apparaît pas, le scénario s'arrête là.",               \
      "If what it looks for does not show up, the scenario ends there.")                          \
    X(OrderLabel, "Ordre", "Order")                                                               \
    X(MoveUp, "Plus tôt", "Earlier")                                                              \
    X(MoveDown, "Plus tard", "Later")                                                             \
    X(DeleteStep, "Supprimer cette action", "Delete this action")                                 \
    X(ScenarioAfter, "Ensuite", "Afterwards")                                                     \
    X(AgainLabel, "Recommencer", "Again")                                                         \
    X(AgainWhile, "Tant que c'est vrai", "While it is true")                                      \
    X(AgainEach, "À chaque apparition", "Each time it shows")                                     \
    X(RestLabel, "Pause à la fin", "Pause at the end")                                            \
    X(HintRest, "Le temps que l'écran change", "The time the screen takes to change")             \
    X(RunLimit, "Nombre de fois", "Number of times")                                              \
    X(HintRunLimit, "0 : sans fin", "0: endless")                                                 \
    X(Priority, "Priorité", "Priority")                                                           \
    X(DeleteScenario, "Supprimer ce scénario", "Delete this scenario")                            \
    X(ScenarioPlays, "Ses conditions sont remplies", "Its conditions are met")                    \
    X(ScenarioWouldPlay, "Il se jouerait maintenant", "It would play now")                        \
    X(ScenarioWouldNotPlay, "Il ne se jouerait pas", "It would not play")                         \
    X(ConditionsMet, "Conditions remplies : {}", "Conditions met: {}")                            \
    X(ConditionMet, "Condition remplie", "Condition met")                                         \
    X(ConditionUnmet, "Condition non remplie", "Condition not met")                               \
    /* Choisir une image sur l'écran figé */                                                      \
    X(CropTitle, "Entourez le bouton", "Frame the button")                                        \
    X(CropHint, "Glissez le doigt autour, ou touchez-le", "Drag around it, or tap it")            \
    X(CropDone, "Ajustez si besoin", "Adjust if needed")                                          \
    X(CropClick, "Le rond montre où Helix cliquera", "The ring shows where Helix will click")     \
    X(ImageFound, "Image trouvée", "Picture found")                                               \
    X(ImageMissing, "Image introuvable", "Picture not found")                                     \
    X(ImageLikeness, "Ressemblance : {}", "Likeness: {}")                                         \
    X(ImageBest, "Au mieux {} de ressemblance", "{} likeness at best")                            \
    X(TextPickTitle, "Touchez un texte", "Tap a text")                                            \
    X(TextPickHint, "Un bouton, un mot ou un nombre", "A button, a word or a number")             \
    X(TextPickNarrow, "Retouchez pour ne garder qu'un mot", "Tap again to keep a single word")    \
    X(TextPickDone, "Validez, ou touchez un autre texte", "Confirm, or tap another text")         \
    X(TextReading, "Lecture de l'écran…", "Reading the screen…")                                  \
    X(TextReadingHint, "Un instant", "One moment")                                                \
    X(TextNone, "Aucun texte lisible", "No readable text")                                        \
    X(TextNoneHint, "Essayez plutôt « Cliquer sur une image »", "Try “Click on a picture” instead") \
    X(TextFound, "Texte trouvé", "Text found")                                                    \
    X(TextMissing, "Texte introuvable", "Text not found")                                         \
    X(NumberRead, "Nombre lu : {}", "Number read: {}")                                            \
    X(NumberMissing, "Aucun nombre lu", "No number read")                                         \
    X(NumberMissingHint, "Il n'est plus à cet endroit", "It is no longer at that spot")           \
    X(WouldClick, "Helix cliquerait", "Helix would click")                                        \
    X(WouldNotClick, "Helix ne cliquerait pas", "Helix would not click")                          \
    X(Quoted, "« {} »", "“{}”")                                                                   \
    /* Configs */                                                                                 \
    X(Configuration, "Configuration", "Setup")                                                    \
    X(Configurations, "Configurations", "Setups")                                                 \
    X(ConfigNumber, "Config {}", "Setup {}")                                                      \
    X(AppInFront, "Appli ouverte", "Open app")                                                    \
    X(NoAppInFront,                                                                               \
      "Pour donner sa config à une appli, ouvrez-la, puis revenez ici par le panneau.",           \
      "To give an app its own setup, open it, then come back here from the panel.")               \
    X(OwnConfig, "Config propre à {}", "Own setup for {}")                                        \
    X(OwnConfigNote,                                                                              \
      "Ses curseurs, leurs positions et leurs temps se chargent dès que l'appli s'ouvre. "        \
      "Les clics s'arrêtent quand la config change.",                                             \
      "Its cursors, their positions and timings load as soon as the app opens. "                  \
      "Clicks stop when the setup changes.")                                                      \
    X(GeneralConfigs, "Configs générales", "General setups")                                      \
    X(GeneralConfig, "Utilisée", "In use")                                                        \
    X(AddConfig, "Nouvelle config", "New setup")                                                  \
    X(DeleteConfig, "Supprimer la config {}", "Delete setup {}")                                  \
    X(GeneralNote,                                                                                \
      "Pour toutes les applis qui n'ont pas la leur. Une nouvelle config part d'une copie "       \
      "de celle utilisée.",                                                                       \
      "For every app without its own. A new setup starts as a copy of the one in use.")           \
    X(AppConfigs, "Configs par appli", "Setups by app")                                           \
    X(OneCursor, "1 curseur", "1 cursor")                                                         \
    X(ManyCursors, "{} curseurs", "{} cursors")                                                   \
    X(LoadWhenOpened, "Charger à l'ouverture", "Load when it opens")                              \
    X(EditInTheApp, "Pour la modifier, ouvrez l'appli.", "Open the app to change it.")            \
    X(DeleteThisConfig, "Supprimer cette config", "Delete this setup")                            \
    X(YourFinger, "Votre doigt", "Your finger")                                                   \
    X(PauseOnTouch, "Pause quand je touche l'écran", "Pause when I touch")                        \
    X(ResumeAfter, "Reprendre après", "Resume after")                                             \
    X(PauseNote,                                                                                  \
      "Android ne dit pas quand le doigt se lève : au-delà de ce délai, les clics reprennent "    \
      "même s'il est encore posé.",                                                               \
      "Android does not tell when the finger lifts: past this delay, clicks resume even if it "   \
      "is still down.")                                                                           \
    X(HintResume, "Relancé à chaque nouveau toucher", "Restarts with every new touch")            \
    X(Display, "Affichage", "Display")                                                            \
    X(PanelSize, "Taille du panneau", "Panel size")                                               \
    X(CursorSize, "Taille des curseurs", "Cursor size")                                           \
    X(PanelOpacity, "Opacité du panneau", "Panel opacity")                                        \
    X(KeepAwake, "Garder l'écran allumé", "Keep the screen on")                                   \
    X(KeepAwakeNote, "Pas de veille tant que le panneau est affiché.",                            \
      "No sleep while the panel is shown.")                                                       \
    X(LanguageLabel, "Langue", "Language")                                                        \
    /* Mise à jour */                                                                             \
    X(Updates, "Mises à jour", "Updates")                                                         \
    X(CheckUpdates, "Vérifier automatiquement", "Check automatically")                            \
    X(SearchUpdate, "Rechercher une mise à jour", "Look for an update")                           \
    X(Searching, "Recherche…", "Looking…")                                                        \
    X(UpToDate, "À jour", "Up to date")                                                           \
    X(SearchFailed, "Échec", "Failed")                                                            \
    X(SearchFailedNote, "GitHub ne répond pas. Vérifiez votre connexion, puis réessayez.",        \
      "GitHub does not answer. Check your connection, then try again.")                           \
    X(CheckUpdatesNote, "Helix consulte GitHub, et ne lui envoie rien.",                          \
      "Helix checks GitHub, and sends it nothing.")                                               \
    X(WhatsNew, "Nouveautés", "What's new")                                                       \
    X(NoNotes, "Pas de journal pour cette version.", "No notes for this version.")                \
    X(NewVersion, "Nouvelle version", "New version")                                              \
    X(UpdateTitle, "Nouvelle version disponible", "New version available")                        \
    X(UpdateVersion, "Helix {}", "Helix {}")                                                      \
    X(UpdateNow, "Mettre à jour", "Update")                                                       \
    X(UpdateDownloading, "Téléchargement…", "Downloading…")                                       \
    X(UpdateInstalling, "Installation…", "Installing…")                                           \
    X(UpdateFailed, "Échec : réessayer", "Failed: try again")                                     \
    X(UpdateClosesHelix, "Les clics s'arrêtent et Helix se ferme le temps de l'installation.",    \
      "Clicks stop and Helix closes while it installs.")                                          \
    /* Résumé d'un curseur dans la liste */                                                       \
    X(SummaryOff, "Désactivé", "Off")                                                             \
    X(SummaryAfter, "Après le {}", "After {}")                                                    \
    X(SummaryBefore, "Avant le {}", "Before {}")                                                  \
    X(SummaryLeaderOff, "Le {} est désactivé", "{} is off")                                       \
    X(SummaryColor, "Couleur", "Colour")                                                          \
    X(SummaryImage, "Image", "Picture")                                                           \
    X(SummaryText, "Texte", "Text")                                                               \
    X(SummaryNumber, "Nombre", "Number")                                                          \
    X(SummaryAlways, "Toujours", "Always")                                                        \
    X(SummaryEmpty, "À compléter", "To complete")                                                 \
    X(SummaryNoScenario, "Sans scénario", "No scenario")                                          \
    /* Menu : page d'un curseur */                                                                \
    X(CursorEnabled, "Actif", "Active")                                                           \
    X(WhenToClick, "Quand cliquer", "When to click")                                              \
    X(TriggerLabel, "Déclencheur", "Trigger")                                                     \
    X(TriggerInterval, "Son rythme", "On its own")                                                \
    X(TriggerAfter, "Après un autre", "After another")                                            \
    X(TriggerBefore, "Avant un autre", "Before another")                                          \
    X(TriggerScenario, "Un scénario", "A scenario")                                               \
    X(PlayedBy, "Il ne clique que quand le scénario {} le demande.",                              \
      "It only clicks when scenario {} asks for it.")                                             \
    X(PlayedByNone, "Aucun scénario ne l'utilise : ce curseur ne clique pas.",                    \
      "No scenario uses it: this cursor does not click.")                                         \
    X(FollowedCursor, "Curseur suivi", "Follows")                                                 \
    X(PrecededCursor, "Avant le curseur", "Before cursor")                                        \
    X(BeforeNote,                                                                                 \
      "Il clique juste avant l'autre, à chaque fois. Si sa condition l'arrête, l'autre clique quand " \
      "même.",                                                                                    \
      "It clicks just before the other one, every time. If its condition stops it, the other one " \
      "still clicks.")                                                                            \
    X(FollowDelay, "Délai", "Delay")                                                              \
    X(NobodyToFollow, "« Après un autre » : aucun curseur à suivre pour l'instant.",              \
      "“After another”: there is no cursor to follow yet.")                                       \
    X(FollowedIsOff, "Le curseur {} est désactivé : celui-ci ne cliquera pas.",                   \
      "Cursor {} is off, so this one will not click.")                                            \
    X(TimingSection, "Rythme", "Timing")                                                          \
    X(FollowShared, "Suivre le rythme commun", "Follow the shared timing")                        \
    X(ScreenCondition, "Attendre à l'écran", "Wait for on screen")                                \
    X(TargetLabel, "Chercher", "Look for")                                                        \
    X(TargetColor, "Une couleur", "A colour")                                                     \
    X(TargetImage, "Une image", "A picture")                                                      \
    X(TargetText, "Un texte", "A text")                                                           \
    X(ChooseImage, "Entourer l'image à l'écran", "Frame the picture on screen")                   \
    X(ChangeImage, "Changer d'image", "Change the picture")                                       \
    X(TestWatch, "Tester maintenant", "Test now")                                                 \
    X(Likeness, "Ressemblance", "Likeness")                                                       \
    X(ImageNote,                                                                                  \
      "Helix la cherche sur tout l'écran et clique dessus, même si elle s'est déplacée. "         \
      "Il ne la voit pas sous son propre panneau.",                                               \
      "Helix looks for it on the whole screen and clicks on it, even if it has moved. "           \
      "It cannot see it under its own panel.")                                                    \
    X(ImageGoneNote, "Tant qu'elle n'est pas à l'écran, Helix clique sous le curseur.",           \
      "While it is not on screen, Helix clicks under the cursor.")                                \
    X(NoImageYet, "Aucune image choisie : ce curseur ne clique pas.",                             \
      "No picture chosen: this cursor does not click.")                                           \
    X(ChooseText, "Toucher un texte à l'écran", "Tap a text on screen")                           \
    X(ChosenText, "Texte", "Text")                                                                \
    X(TextUse, "Regarder", "Use")                                                                 \
    X(TextUseWords, "Le texte", "The text")                                                       \
    X(TextUseNumber, "Son nombre", "Its number")                                                  \
    X(TextIs, "Si présent", "If there")                                                           \
    X(TextIsNot, "Si absent", "If gone")                                                          \
    X(NumberFrom, "À partir de", "From")                                                          \
    X(NumberUpTo, "Jusqu'à", "Up to")                                                             \
    X(NumberLimit, "Nombre", "Number")                                                            \
    X(HintNumber, "Comparé à celui qui est lu à l'écran", "Compared with the one read on screen") \
    X(TextNote,                                                                                   \
      "Helix le cherche sur tout l'écran et clique dessus, même s'il s'est déplacé. "             \
      "Il ne le voit pas sous son propre panneau.",                                               \
      "Helix looks for it on the whole screen and clicks on it, even if it has moved. "           \
      "It cannot see it under its own panel.")                                                    \
    X(TextGoneNote, "Tant qu'il n'est pas à l'écran, Helix clique sous le curseur.",              \
      "While it is not on screen, Helix clicks under the cursor.")                                \
    X(NumberNote,                                                                                 \
      "Helix lit ce nombre toujours au même endroit, et clique sous le curseur : posez-le sur "   \
      "le bouton.",                                                                               \
      "Helix always reads this number at the same spot, and clicks under the cursor: put it on "  \
      "the button.")                                                                              \
    X(NoTextYet, "Aucun texte choisi : ce curseur ne clique pas.",                                \
      "No text chosen: this cursor does not click.")                                              \
    X(ReaderNote,                                                                                 \
      "La lecture se fait sur le téléphone, avec un outil de Google. Il envoie à Google des "     \
      "statistiques d'utilisation, jamais votre écran ni le texte lu.",                           \
      "Reading happens on the phone, with a tool from Google. It sends Google usage "             \
      "statistics, never your screen or the text it reads.")                                      \
    X(ColorRuleLabel, "Cliquer", "Click")                                                         \
    X(ColorOff, "Toujours", "Always")                                                             \
    X(ColorIs, "Si présente", "If there")                                                         \
    X(ColorIsNot, "Si absente", "If gone")                                                        \
    X(WatchedColor, "Couleur surveillée", "Watched colour")                                       \
    X(TakeColor, "Prendre la couleur sous le curseur", "Take the colour under the cursor")        \
    X(PickColor, "Choisir la couleur à l'écran", "Pick the colour on screen")                     \
    X(PickerHint, "Glissez le doigt jusqu'à la couleur", "Drag to the colour")                    \
    X(PlaceTitle, "Où cliquer ?", "Where to click?")                                              \
    X(PlaceHint, "Glissez le doigt jusqu'à l'endroit", "Drag to the spot")                        \
    X(Cancel, "Annuler", "Cancel")                                                                \
    X(Tolerance, "Tolérance", "Tolerance")                                                        \
    X(Recheck, "Vérifier avant chaque clic", "Check before every click")                          \
    X(RecheckNote, "Plus sûr, mais 3 clics par seconde au maximum.",                              \
      "Safer, but 3 clicks per second at most.")                                                  \
    X(Settle, "Attendre après un clic", "Wait after a click")                                     \
    X(HintSettle, "Le temps que le bouton disparaisse", "The time the button takes to go")        \
    X(SettleNote,                                                                                 \
      "Avant de regarder de nouveau l'écran. Trop court, Helix voit encore le bouton et clique "  \
      "deux fois.",                                                                               \
      "Before looking at the screen again. Too short, and Helix still sees the button and "       \
      "clicks twice.")                                                                            \
    X(ColorNeedsNewerAndroid, "Cette condition demande Android 11 ou plus récent.",               \
      "This condition needs Android 11 or later.")                                                \
    X(AtATime, "{} à la fois", "{} at a time")                                                    \
    X(AgainWhileThere, "Recommencer tant qu'elle est là", "Repeat while it is there")             \
    X(AgainWhileGone, "Recommencer tant qu'elle est absente", "Repeat while it is gone")          \
    X(AgainWhileSo, "Recommencer tant que c'est le cas", "Repeat while it is so")                 \
    X(AgainNote,                                                                                  \
      "Une fois le nombre de clics atteint, Helix regarde l'écran et recommence. Désactivé, le "  \
      "curseur s'arrête pour de bon.",                                                            \
      "Once the number of clicks is reached, Helix looks at the screen and starts again. When "   \
      "off, the cursor stops for good.")                                                          \
    X(Motion, "Geste", "Gesture")                                                                 \
    X(MotionLabel, "Action", "Action")                                                            \
    X(MotionTap, "Toucher", "Tap")                                                                \
    X(MotionSwipe, "Glisser", "Swipe")                                                            \
    X(SwipeTime, "Durée du glissement", "Swipe duration")                                         \
    X(HintSwipe, "Plus court, plus rapide", "Shorter is faster")                                  \
    X(HoldStart, "Appui avant de glisser", "Hold before swiping")                                 \
    X(HintHoldStart, "0 : part aussitôt", "0: leaves at once")                                    \
    X(HoldEnd, "Appui à l'arrivée", "Hold at the end")                                            \
    X(HintHoldEnd, "0 : se lève aussitôt", "0: lifts at once")                                    \
    X(NoHold, "Aucun", "None")                                                                    \
    X(SwipeNote,                                                                                  \
      "À l'écran, déplacez les deux bouts, le départ et la flèche d'arrivée. "                    \
      "Le tout dure 60 s au maximum : c'est la limite d'Android.",                                \
      "On the screen, drag both ends: the start and the arrow. "                                  \
      "It all lasts 60 s at most: that is Android's limit.")                                      \
    X(Method, "Façon de cliquer", "How to click")                                                 \
    X(MethodLabel, "Méthode", "Method")                                                           \
    X(MethodFinger, "Doigt simulé", "Fake finger")                                                \
    X(MethodDirect, "Clic direct", "Direct click")                                                \
    X(MethodNote,                                                                                 \
      "Active le bouton sans toucher l'écran : votre doigt n'est pas gêné. Dans un jeu, Helix "   \
      "repasse tout seul au doigt simulé.",                                                       \
      "Triggers the button without touching the screen, so your finger is free. In a game, "      \
      "Helix goes back to the fake finger by itself.")                                            \
    X(Appearance, "Apparence", "Appearance")                                                      \
    X(CursorTint, "Couleur du curseur", "Cursor colour")                                          \
    X(CustomColor, "Autre couleur", "Another colour")                                             \
    X(Hue, "Teinte", "Hue")                                                                       \
    X(Saturation, "Saturation", "Saturation")                                                     \
    X(Brightness, "Luminosité", "Brightness")                                                     \
    X(DeleteCursor, "Supprimer ce curseur", "Delete this cursor")                                 \
    X(DeleteAgain, "Appuyez encore pour supprimer", "Tap again to delete")                        \
    /* Menu : saisie au clavier */                                                                \
    X(HintInterval, "0 : aussi vite que possible", "0: as fast as possible")                      \
    X(HintUpTo, "Une attente différente à chaque clic", "A different wait for every click")       \
    X(HintPress, "0 : choisie automatiquement", "0: chosen automatically")                        \
    X(HintCount, "0 : sans fin", "0: endless")                                                    \
    X(HintDelay, "0 : tout de suite", "0: right away")                                            \
    X(HintDelayBefore, "Entre ce clic et celui de l'autre", "Between this click and the other one") \
    X(HintMax, "{} au maximum", "{} at most")                                                     \
    X(Clicks, "clics", "clicks")                                                                  \
    X(Confirm, "Valider", "Confirm")

enum class Text {
#define X(id, fr, en) id,
    HELIX_TEXTS(X)
#undef X
};

// Les textes et formats d'une langue.
class Strings {
public:
    explicit Strings(Language language = Language::French) : language_(language) {}

    const char* operator()(Text id) const;
    std::string operator()(Text id, const std::string& value) const;  // Remplace « {} ».

    std::string number(Duration duration) const;  // « 1,5 » ou « 1.5 »
    std::string duration(Duration duration) const;  // « 1,5 s » ou « 1.5 s »
    // « 100 ms », ou « 100–300 ms » et « 800 ms – 2 s » pour une attente au hasard.
    std::string wait(Duration duration, const Spread& spread) const;
    std::string percent(int value) const;           // « 60 % » ou « 60% »
    std::string count(std::int64_t value) const;    // « 1 250 » ou « 1,250 »
    // « 10 clics/s », « 12 clics/min »… vide quand le rythme n'a rien d'instructif.
    std::string clickRate(std::int64_t intervalMs) const;
    char decimalSeparator() const { return language_ == Language::French ? ',' : '.'; }

private:
    Language language_;
};

}  // namespace helix
