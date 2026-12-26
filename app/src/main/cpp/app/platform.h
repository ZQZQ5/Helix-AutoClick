#pragma once

#include "core/config.h"
#include "core/update_flow.h"
#include "engine/gesture.h"

namespace helix {

// Une fenêtre dessinée par le C++. Mêmes valeurs que dans NativeBridge.java.
using SurfaceId = int;
inline constexpr SurfaceId kHomeSurface = 0;
inline constexpr SurfaceId kPanelSurface = 1;
inline constexpr SurfaceId kMenuSurface = 2;
inline constexpr SurfaceId kPickerSurface = 3;
inline constexpr SurfaceId kPathSurface = 4;  // Les trajectoires des glissements, sur tout l'écran.
inline constexpr SurfaceId kBannerSurface = 5;  // « Capture réussie », en haut de l'écran.
inline constexpr SurfaceId kFirstCursorSurface = 100;  // + Cursor::id
// L'arrivée d'un glissement, + Cursor::id. Au-delà du plus grand identifiant accepté.
inline constexpr SurfaceId kFirstSwipeSurface = 1'000'000'200;

// Ce que seul Android sait faire. Tout doit pouvoir être appelé depuis n'importe quel thread.
class Platform {
public:
    virtual ~Platform() = default;

    // La fin est signalée par App::gestureFinished(). Faux si le système refuse.
    virtual bool dispatchGesture(const Gesture& gesture) = 0;
    // Appuis acceptés dans un même geste ; fixe pendant toute la vie de l'appli.
    virtual std::size_t maxStrokes() const = 0;

    // Clique sur le bouton qui se trouve à cet endroit, sans toucher l'écran. Rend la main tout de
    // suite ; répond toujours par App::directFinished(). Une demande pour un curseur dont la
    // précédente n'a pas répondu est abandonnée, avec NoAnswer.
    virtual void directClick(const DirectClick& click) = 0;
    // Lire les boutons des autres applis, seulement tant qu'un curseur en a besoin.
    virtual void setNodeAccess(bool on) = 0;

    // Tout thread. Fait rappeler App::called() bientôt, sur le thread principal.
    virtual void callBack() = 0;

    // Demande au service de relire App::windows().
    virtual void syncWindows() = 0;
    virtual void requestFrame(SurfaceId surface) = 0;

    // Captures d'écran, pour les conditions de couleur (Android 11 ou plus récent).
    virtual bool canCaptureScreen() const = 0;
    // Répétées aussi vite que le système l'accepte tant que `on` : App::watchCaptured().
    virtual void watchScreen(bool on) = 0;
    // Une seule, une fois les fenêtres de Helix effacées : App::pickCaptured().
    // `withText` : lire aussi son texte, qui arrive ensuite par App::pickRead().
    virtual void captureForPick(bool withText) = 0;
    // Une image de l'écran sans Helix dessus, dans la galerie : App::screenshotTaken() quand elle
    // est prise, puis App::screenshotDone() quand elle est enregistrée ou perdue. Toujours les deux.
    // `quality` : voir Config::captureQuality.
    virtual void takeScreenshot(int quality) = 0;

    // Vidéo de l'écran (Android 10 ou plus récent).
    virtual bool canRecordScreen() const = 0;
    // Android demande d'abord son accord à l'utilisateur, à chaque fois : App::recordingStarted(),
    // puis App::recordingStopped() à la fin. La seconde seule s'il refuse.
    virtual void startRecording(const Recording& options) = 0;
    virtual void stopRecording() = 0;
    virtual void pauseRecording(bool on) = 0;  // Ce qui se passe pendant n'est pas dans la vidéo.

    virtual void openServiceSettings() = 0;
    virtual bool mayBlockAccess() const = 0;  // Voir UiState.
    virtual void openAppInfo() = 0;
    virtual void hapticTick() = 0;

    virtual void openHome() = 0;  // Amène l'écran principal au premier plan.

    // Être prévenu, par App::appInFront(), chaque fois qu'une autre appli s'affiche.
    virtual void watchApps(bool on) = 0;
    // Demander une fois quelle appli est affichée. Même réponse, plus tard, ou aucune.
    virtual void askAppInFront() = 0;

    // Mise à jour depuis GitHub.
    virtual Version appVersion() const = 0;
    // Cherche la dernière version publiée : App::releaseFound(), ou App::updateSearchFailed() sans
    // réponse lisible (pas de réseau, le plus souvent).
    virtual void checkForUpdate() = 0;
    // Télécharge et installe : App::updateDownloaded(), updateInstalling(), updateStopped().
    virtual void installUpdate(const Release& release) = 0;
};

}  // namespace helix
