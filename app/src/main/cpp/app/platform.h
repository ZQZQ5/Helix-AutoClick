#pragma once

#include "engine/gesture.h"

namespace helix {

// Une fenêtre dessinée par le C++. Mêmes valeurs que dans NativeBridge.java.
using SurfaceId = int;
inline constexpr SurfaceId kHomeSurface = 0;
inline constexpr SurfaceId kPanelSurface = 1;
inline constexpr SurfaceId kMenuSurface = 2;
inline constexpr SurfaceId kPickerSurface = 3;
inline constexpr SurfaceId kFirstCursorSurface = 100;  // + Cursor::id

// Ce que seul Android sait faire. Tout doit pouvoir être appelé depuis n'importe quel thread.
class Platform {
public:
    virtual ~Platform() = default;

    // La fin est signalée par App::gestureFinished(). Faux si le système refuse.
    virtual bool dispatchGesture(const Gesture& gesture) = 0;
    // Appuis acceptés dans un même geste ; fixe pendant toute la vie de l'appli.
    virtual std::size_t maxStrokes() const = 0;

    // Demande au service de relire App::windows().
    virtual void syncWindows() = 0;
    virtual void requestFrame(SurfaceId surface) = 0;

    // Captures d'écran, pour les conditions de couleur (Android 11 ou plus récent).
    virtual bool canCaptureScreen() const = 0;
    // Répétées aussi vite que le système l'accepte tant que `on` : App::watchCaptured().
    virtual void watchScreen(bool on) = 0;
    // Une seule, une fois les fenêtres de Helix effacées : App::pickCaptured().
    virtual void captureForPick() = 0;

    virtual void openServiceSettings() = 0;
    virtual void hapticTick() = 0;
};

}  // namespace helix
