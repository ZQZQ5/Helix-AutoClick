package com.helix.autoclick;

import android.accessibilityservice.AccessibilityService;
import android.annotation.TargetApi;
import android.graphics.Bitmap;
import android.hardware.HardwareBuffer;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Display;

/**
 * Captures d'écran pour les conditions de couleur, une à la fois, au rythme qu'Android accepte.
 * Créée seulement à partir d'Android 11 : avant, les classes qu'elle utilise n'existent pas.
 */
@TargetApi(30)
final class ScreenCapture {
    // Android refuse deux demandes trop proches : 1 s sous Android 11, 333 ms ensuite.
    // kColorLifetime, dans planner.cpp, doit rester plus long.
    private static final long INTERVAL_MS = Build.VERSION.SDK_INT >= 31 ? 340 : 1010;
    private static final long TOO_SOON_RETRY_MS = 40;
    private static final long FAILURE_RETRY_MS = 1500;  // Écran qui tourne ou qui s'éteint.
    private static final long ANSWER_TIMEOUT_MS = 3000;
    // Le temps que les fenêtres de Helix, devenues transparentes, quittent vraiment l'écran.
    private static final long HIDE_DELAY_MS = 150;

    private final AccessibilityService service;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final HandlerThread thread = new HandlerThread("helix-captures");
    private final Handler handler;
    private final Runnable request = this::request;
    private volatile boolean watching;

    // Le reste n'est touché que par le thread des captures.
    private Request current;
    private long earliest;  // Comme les autres instants : SystemClock.uptimeMillis().
    private boolean pickWanted;
    private long pickFrom;
    private boolean stopped;

    ScreenCapture(AccessibilityService service) {
        this.service = service;
        thread.start();
        handler = new Handler(thread.getLooper());
    }

    /** Tout thread. Captures répétées vers NativeBridge.watchCaptured(). */
    void watch(boolean on) {
        boolean starting = on && !watching;
        watching = on;
        if (starting) handler.post(this::schedule);
    }

    /** Tout thread. Une capture, sans Helix dessus. Rappelle toujours pickCaptured(). */
    void pick() {
        // Par la boucle principale : les fenêtres y passent à l'opacité 0 juste avant.
        main.post(() -> {
            if (!handler.post(this::startPick)) NativeBridge.pickCaptured(null);
        });
    }

    void stop() {
        watching = false;
        handler.post(() -> {
            stopped = true;
            if (pickWanted) finishPick(null);
            thread.quitSafely();
        });
    }

    private void startPick() {
        pickWanted = true;
        pickFrom = SystemClock.uptimeMillis() + HIDE_DELAY_MS;
        if (stopped) {
            finishPick(null);
        } else {
            schedule();
        }
    }

    private void schedule() {
        handler.removeCallbacks(request);
        if (current != null || !(watching || pickWanted)) return;
        handler.postAtTime(request, pickWanted ? Math.max(earliest, pickFrom) : earliest);
    }

    private void request() {
        if (!(watching || pickWanted)) return;
        earliest = SystemClock.uptimeMillis() + INTERVAL_MS;
        current = new Request(pickWanted);
        handler.postDelayed(current.timeout, ANSWER_TIMEOUT_MS);
        try {
            service.takeScreenshot(Display.DEFAULT_DISPLAY, handler::post, current);
        } catch (RuntimeException refused) {
            Log.w("Helix", "Capture refusée", refused);
            finish(current, null, false);
        }
    }

    private void finish(Request done, Bitmap image, boolean tooSoon) {
        if (done != current) {  // Réponse arrivée après l'expiration.
            if (image != null) image.recycle();
            return;
        }
        current = null;
        handler.removeCallbacks(done.timeout);
        long now = SystemClock.uptimeMillis();
        if (image == null) earliest = now + (tooSoon ? TOO_SOON_RETRY_MS : FAILURE_RETRY_MS);
        if (done.pick) {
            boolean retry = tooSoon && now < pickFrom + ANSWER_TIMEOUT_MS;
            if (!retry) finishPick(image);
        } else if (image != null) {
            if (watching) NativeBridge.watchCaptured(image, done.requestedAtNanos);
            image.recycle();
        }
        schedule();
    }

    private void finishPick(Bitmap image) {
        pickWanted = false;
        main.post(() -> {
            NativeBridge.pickCaptured(image);
            if (image != null) image.recycle();
        });
    }

    /**
     * Copie lisible par le processeur, ou null. Android livre l'image en mémoire graphique, et
     * n'offre aucun moyen de la recopier dans un Bitmap existant : recycle() libère donc chaque
     * copie dès qu'elle est lue, sans attendre le ramasse-miettes.
     */
    private static Bitmap readable(AccessibilityService.ScreenshotResult result) {
        try (HardwareBuffer buffer = result.getHardwareBuffer()) {
            Bitmap hardware = Bitmap.wrapHardwareBuffer(buffer, result.getColorSpace());
            if (hardware == null) return null;
            Bitmap copy = hardware.copy(Bitmap.Config.ARGB_8888, false);
            hardware.recycle();
            return copy;
        } catch (RuntimeException unreadable) {
            Log.w("Helix", "Capture illisible", unreadable);
            return null;
        }
    }

    private final class Request implements AccessibilityService.TakeScreenshotCallback {
        final boolean pick;
        final long requestedAtNanos = System.nanoTime();
        final Runnable timeout = () -> finish(this, null, false);

        Request(boolean pick) {
            this.pick = pick;
        }

        @Override
        public void onSuccess(AccessibilityService.ScreenshotResult result) {
            finish(this, readable(result), false);
        }

        @Override
        public void onFailure(int error) {
            finish(this, null,
                    error == AccessibilityService.ERROR_TAKE_SCREENSHOT_INTERVAL_TIME_SHORT);
        }
    }
}
