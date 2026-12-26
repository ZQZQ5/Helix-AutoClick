package com.helix.autoclick;

import android.accessibilityservice.AccessibilityService;
import android.annotation.TargetApi;
import android.graphics.Bitmap;
import android.graphics.ColorSpace;
import android.hardware.HardwareBuffer;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.util.Log;
import android.view.Display;

import java.io.IOException;

/**
 * Captures d'écran, une à la fois, au rythme qu'Android accepte : pour ce que les curseurs attendent à
 * l'écran, et pour la galerie. Android n'a pas d'autre porte pour lire l'écran d'une autre appli : même en C++,
 * une appli n'accède pas à la mémoire de l'affichage.
 * Créée seulement à partir d'Android 11 : avant, les classes qu'elle utilise n'existent pas.
 */
@TargetApi(30)
final class ScreenCapture {
    // Android refuse deux demandes trop proches : 1 s sous Android 11, 333 ms ensuite.
    // kReadingLifetime, dans planner.cpp, doit rester plus long.
    private static final long INTERVAL_MS = Build.VERSION.SDK_INT >= 31 ? 340 : 1010;
    private static final long TOO_SOON_RETRY_MS = 40;
    private static final long FAILURE_RETRY_MS = 1500;  // Écran qui tourne ou qui s'éteint.
    private static final long ANSWER_TIMEOUT_MS = 3000;
    // Le temps que les fenêtres de Helix, devenues transparentes, quittent vraiment l'écran.
    private static final long HIDE_DELAY_MS = 150;
    // android.hardware.DataSpace, à partir d'Android 13 seulement.
    private static final int DATA_SPACE_SRGB = 142671872;
    private static final int DATA_SPACE_DISPLAY_P3 = 143261696;

    private final AccessibilityService service;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final HandlerThread thread = new HandlerThread("helix-captures");
    private final Handler handler;
    private final Runnable request = this::request;
    private final TextReader reader;  // Touché par le seul thread des captures.
    private volatile boolean watching;
    private volatile int saveQuality = NativeBridge.LOSSLESS;

    // Le reste n'est touché que par le thread des captures.
    private Request current;
    private long earliest;  // Comme les autres instants : SystemClock.uptimeMillis().
    private Purpose wanted = Purpose.WATCH;  // WATCH : rien de plus que la surveillance.
    private long wantedFrom;
    private boolean stopped;

    /**
     * WATCH : ce que les curseurs surveillent ; PICK : pour y choisir une couleur ou une image ;
     * PICK_TEXT : de même, avec son texte ; SAVE : une image pour la galerie.
     */
    private enum Purpose { WATCH, PICK, PICK_TEXT, SAVE }

    ScreenCapture(AccessibilityService service) {
        this.service = service;
        thread.start();
        handler = new Handler(thread.getLooper());
        reader = new TextReader(service, handler);
    }

    /** Tout thread. Captures répétées vers NativeBridge.watchCaptured(). */
    void watch(boolean on) {
        boolean starting = on && !watching;
        watching = on;
        if (starting) handler.post(this::schedule);
    }

    /**
     * Tout thread. Une capture, sans Helix dessus. Rappelle toujours pickCaptured() ; si elle a
     * réussi et que withText est vrai, rappelle ensuite pickRead().
     */
    void pick(boolean withText) {
        ask(withText ? Purpose.PICK_TEXT : Purpose.PICK);
    }

    /**
     * Tout thread. Une capture, sans Helix dessus, pour la galerie. Rappelle screenshotDone().
     * quality : de 1 à NativeBridge.LOSSLESS.
     */
    void save(int quality) {
        saveQuality = quality;
        ask(Purpose.SAVE);
    }

    private void ask(Purpose purpose) {
        // Par la boucle principale : les fenêtres y passent à l'opacité 0 juste avant.
        main.post(() -> {
            if (!handler.post(() -> start(purpose))) giveUp(purpose);
        });
    }

    void stop() {
        watching = false;
        handler.post(() -> {
            stopped = true;
            answer(null);
            reader.close();
            thread.quitSafely();
        });
    }

    private void start(Purpose purpose) {
        answer(null);  // Le C++ n'en demande qu'une à la fois.
        wanted = purpose;
        wantedFrom = SystemClock.uptimeMillis() + HIDE_DELAY_MS;
        if (stopped) {
            answer(null);
        } else {
            schedule();
        }
    }

    private void schedule() {
        handler.removeCallbacks(request);
        if (current != null || !needed()) return;
        handler.postAtTime(request,
                wanted != Purpose.WATCH ? Math.max(earliest, wantedFrom) : earliest);
    }

    private boolean needed() {
        return watching || wanted != Purpose.WATCH;
    }

    private void request() {
        if (!needed()) return;
        earliest = SystemClock.uptimeMillis() + INTERVAL_MS;
        current = new Request(wanted);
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
        if (done.purpose != Purpose.WATCH) {
            boolean retry = tooSoon && now < wantedFrom + ANSWER_TIMEOUT_MS;
            if (!retry && done.purpose == wanted) answer(image);
        } else if (image != null) {
            if (watching) {
                NativeBridge.watchCaptured(image, done.requestedAtNanos);
                readWatched(image, done.requestedAtNanos);
            }
            image.recycle();
        }
        schedule();
    }

    /** Après les couleurs et les images : lire est plus long, et elles n'ont pas à l'attendre. */
    private void readWatched(Bitmap image, long requestedAtNanos) {
        int[] area = NativeBridge.textArea(image.getWidth(), image.getHeight());
        if (area == null) return;
        TextReader.Found found = reader.read(image, area);
        if (found == null) return;
        NativeBridge.textRead(found.words, found.places, image.getWidth(), image.getHeight(),
                requestedAtNanos);
    }

    /** Répond à la demande en cours, s'il y en a une. image vaut null en cas d'échec. */
    private void answer(Bitmap image) {
        Purpose purpose = wanted;
        wanted = Purpose.WATCH;
        if (image == null) {
            main.post(() -> giveUp(purpose));
        } else {
            // L'image d'abord : la lecture prend un instant, et l'utilisateur voit déjà son écran.
            main.post(() -> NativeBridge.pickCaptured(image));
            if (purpose == Purpose.PICK_TEXT) {
                TextReader.Found found = reader.read(image, null);
                main.post(() -> NativeBridge.pickRead(found == null ? null : found.words,
                        found == null ? null : found.places));
            }
            main.post(image::recycle);
        }
    }

    /** Thread principal. */
    private static void giveUp(Purpose purpose) {
        if (purpose == Purpose.PICK || purpose == Purpose.PICK_TEXT) NativeBridge.pickCaptured(null);
        if (purpose == Purpose.SAVE) NativeBridge.screenshotDone(false);
    }

    /** L'image pour la galerie. Écrite sur un autre thread : les couleurs restent surveillées. */
    private void save(AccessibilityService.ScreenshotResult result) {
        wanted = Purpose.WATCH;
        main.post(NativeBridge::screenshotTaken);
        new Thread(() -> {
            boolean saved = write(result);
            main.post(() -> NativeBridge.screenshotDone(saved));
        }, "helix-image").start();
    }

    private boolean write(AccessibilityService.ScreenshotResult result) {
        GalleryFile file = null;
        int quality = saveQuality;
        try (HardwareBuffer screen = result.getHardwareBuffer()) {
            file = GalleryFile.image(service, quality >= NativeBridge.LOSSLESS);
            boolean written;
            try (ParcelFileDescriptor out = file.open()) {
                int dataSpace = dataSpaceOf(result.getColorSpace());
                // Le C++ lit chaque pixel là où Android l'a posé. Certains téléphones réservent
                // cette mémoire à la puce graphique : il en lit alors une copie.
                written = NativeBridge.writeImage(screen, dataSpace, quality, out.getFd());
                if (!written && out.getStatSize() == 0) {
                    Bitmap copy = readable(result);
                    written = copy != null
                            && NativeBridge.writeImage(copy, dataSpace, quality, out.getFd());
                    if (copy != null) copy.recycle();
                }
            }
            if (written && file.keep()) return true;
        } catch (IOException | RuntimeException refused) {
            Log.w("Helix", "Image non enregistrée", refused);
        }
        if (file != null) file.discard();
        return false;
    }

    private static int dataSpaceOf(ColorSpace colors) {
        if (Build.VERSION.SDK_INT >= 33) return colors.getDataSpace();
        return colors.equals(ColorSpace.get(ColorSpace.Named.DISPLAY_P3))
                ? DATA_SPACE_DISPLAY_P3 : DATA_SPACE_SRGB;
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
        final Purpose purpose;
        final long requestedAtNanos = System.nanoTime();
        final Runnable timeout = () -> finish(this, null, false);

        Request(Purpose purpose) {
            this.purpose = purpose;
        }

        @Override
        public void onSuccess(AccessibilityService.ScreenshotResult result) {
            if (purpose == Purpose.SAVE && this == current && purpose == wanted) {
                current = null;
                handler.removeCallbacks(timeout);
                save(result);
                schedule();
            } else {
                finish(this, readable(result), false);
            }
        }

        @Override
        public void onFailure(int error) {
            finish(this, null,
                    error == AccessibilityService.ERROR_TAKE_SCREENSHOT_INTERVAL_TIME_SHORT);
        }
    }
}
