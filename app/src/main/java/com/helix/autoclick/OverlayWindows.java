package com.helix.autoclick;

import android.content.Context;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Handler;
import android.view.Gravity;
import android.view.WindowManager;

import java.util.ArrayList;
import java.util.List;

/**
 * Les fenêtres flottantes, alignées sur la liste que donne le C++. Thread principal seulement.
 *
 * Android empile dans l'ordre d'ajout et ne sait pas réordonner. Pour glisser une fenêtre sous
 * une autre, on repose donc celle du dessus, et l'ancienne ne part qu'une fois la nouvelle à
 * l'écran : sinon le panneau clignoterait à chaque curseur ajouté.
 */
final class OverlayWindows {
    // Une fenêtre dans NativeBridge.windows().
    private static final int SURFACE = 0;
    private static final int X = 1;
    private static final int Y = 2;
    private static final int WIDTH = 3;
    private static final int HEIGHT = 4;
    private static final int TOUCHABLE = 5;
    private static final int OPACITY = 6;
    private static final int KEEPS_AWAKE = 7;
    private static final int FIELDS = 8;

    private static final long REPLACE_DELAY_MS = 150;

    private final Context context;
    private final WindowManager manager;
    private final Handler main;
    private final List<NativeView> stack = new ArrayList<>();  // Du dessous vers le dessus.
    private final List<NativeView> replaced = new ArrayList<>();
    private final Runnable removeReplaced = () -> removeAll(replaced);

    /** @param service seul un contexte de service d'accessibilité peut poser ces fenêtres. */
    OverlayWindows(Context service, Handler main) {
        context = service;
        manager = (WindowManager) service.getSystemService(Context.WINDOW_SERVICE);
        this.main = main;
    }

    void show(int[] wanted) {
        removeUnwanted(wanted);
        int kept = 0;
        while (kept < stack.size() && stack.get(kept).surface == surfaceAt(wanted, kept)) {
            update(stack.get(kept), wanted, kept * FIELDS);
            kept++;
        }
        // Tout ce qui suit la première différence est à reposer, dans l'ordre.
        List<NativeView> above = stack.subList(kept, stack.size());
        List<NativeView> old = new ArrayList<>(above);
        above.clear();
        if (!old.isEmpty()) {
            replaced.addAll(old);
            main.removeCallbacks(removeReplaced);
            main.postDelayed(removeReplaced, REPLACE_DELAY_MS);
        }
        for (int at = kept * FIELDS; at < wanted.length; at += FIELDS) {
            stack.add(add(wanted, at, contains(old, wanted[at + SURFACE])));
        }
        hideReplaced(wanted);
    }

    /**
     * Une fenêtre remplacée reste un instant sous sa remplaçante. Quand celle-ci doit être
     * invisible, le temps d'une capture, l'ancienne ne doit pas se retrouver sur l'image.
     */
    private void hideReplaced(int[] wanted) {
        for (NativeView view : replaced) {
            if (isShown(wanted, view.surface)) continue;
            WindowManager.LayoutParams params = (WindowManager.LayoutParams) view.getLayoutParams();
            if (params.alpha == 0) continue;
            params.alpha = 0;
            manager.updateViewLayout(view, params);
        }
    }

    void clear() {
        main.removeCallbacks(removeReplaced);
        removeAll(replaced);
        removeAll(stack);
    }

    private void removeUnwanted(int[] wanted) {
        for (int i = stack.size() - 1; i >= 0; i--) {
            if (!isWanted(wanted, stack.get(i).surface)) manager.removeView(stack.remove(i));
        }
    }

    private void removeAll(List<NativeView> views) {
        for (NativeView view : views) manager.removeView(view);
        views.clear();
    }

    private NativeView add(int[] wanted, int at, boolean replacement) {
        NativeView view = new NativeView(context, wanted[at + SURFACE]);
        WindowManager.LayoutParams params = baseParams(view.surface);
        // Une remplaçante prend la place d'une fenêtre identique : aucun fondu à voir.
        if (!replacement) {
            params.windowAnimations = view.surface == NativeBridge.MENU
                    ? R.style.Animation_Helix_Menu : android.R.style.Animation_Toast;
        }
        apply(params, wanted, at);
        manager.addView(view, params);
        return view;
    }

    private void update(NativeView view, int[] wanted, int at) {
        WindowManager.LayoutParams params = (WindowManager.LayoutParams) view.getLayoutParams();
        if (apply(params, wanted, at)) manager.updateViewLayout(view, params);
    }

    /** Renvoie true si quelque chose a changé. */
    private static boolean apply(WindowManager.LayoutParams params, int[] wanted, int at) {
        int flags = wanted[at + TOUCHABLE] != 0
                ? params.flags & ~WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                : params.flags | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
        flags = wanted[at + KEEPS_AWAKE] != 0
                ? flags | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                : flags & ~WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON;
        float alpha = wanted[at + OPACITY] / 100f;
        if (params.flags == flags && params.alpha == alpha
                && params.x == wanted[at + X] && params.y == wanted[at + Y]
                && params.width == wanted[at + WIDTH] && params.height == wanted[at + HEIGHT]) {
            return false;
        }
        params.flags = flags;
        params.alpha = alpha;
        params.x = wanted[at + X];
        params.y = wanted[at + Y];
        params.width = wanted[at + WIDTH];
        params.height = wanted[at + HEIGHT];
        return true;
    }

    /** Fenêtre posée en coordonnées d'écran, les mêmes que celles des gestes. */
    private static WindowManager.LayoutParams baseParams(int surface) {
        // Ce type est « de confiance » : depuis Android 12, un appui qui traverse une fenêtre
        // d'un autre type serait bloqué.
        // FLAG_SPLIT_TOUCH : sans lui, un doigt déjà posé sur un jeu capterait aussi le second,
        // et « Arrêter » ne répondrait pas.
        WindowManager.LayoutParams params = new WindowManager.LayoutParams(
                WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                        | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
                        | WindowManager.LayoutParams.FLAG_SPLIT_TOUCH
                        | WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED,
                PixelFormat.TRANSLUCENT);
        if (surface == NativeBridge.PANEL) {
            // Prévient quand un doigt se pose ailleurs, sans rien lui prendre (voir NativeView).
            params.flags |= WindowManager.LayoutParams.FLAG_WATCH_OUTSIDE_TOUCH;
        }
        params.gravity = Gravity.TOP | Gravity.LEFT;
        params.setTitle("Helix " + surface);
        if (Build.VERSION.SDK_INT >= 30) {
            params.setFitInsetsTypes(0);
            params.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        } else if (Build.VERSION.SDK_INT >= 28) {
            params.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
        return params;
    }

    /** -1 au-delà de la dernière fenêtre. */
    private static int surfaceAt(int[] wanted, int index) {
        int at = index * FIELDS;
        return at < wanted.length ? wanted[at + SURFACE] : -1;
    }

    private static boolean isWanted(int[] wanted, int surface) {
        for (int at = 0; at < wanted.length; at += FIELDS) {
            if (wanted[at + SURFACE] == surface) return true;
        }
        return false;
    }

    private static boolean isShown(int[] wanted, int surface) {
        for (int at = 0; at < wanted.length; at += FIELDS) {
            if (wanted[at + SURFACE] == surface) return wanted[at + OPACITY] > 0;
        }
        return false;
    }

    private static boolean contains(List<NativeView> views, int surface) {
        for (NativeView view : views) {
            if (view.surface == surface) return true;
        }
        return false;
    }
}
