package com.helix.autoclick;

import android.accessibilityservice.AccessibilityService;
import android.accessibilityservice.AccessibilityServiceInfo;
import android.accessibilityservice.GestureDescription;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.graphics.Path;
import android.graphics.Rect;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Display;
import android.view.DisplayCutout;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityEvent;

import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Pose les fenêtres flottantes, clique et capture l'écran quand le C++ le demande.
 * Android le relance seul après un redémarrage, sans que l'écran principal ait été ouvert.
 */
public final class ClickService extends AccessibilityService {
    // Android 7 ne signale pas les changements de fenêtre à un service qui ne demande aucun
    // événement : Helix y cliquerait sur des boutons disparus. Le doigt simulé prend le relais.
    private static final boolean CAN_CLICK_NODES = Build.VERSION.SDK_INT >= 26;

    private static volatile ClickService instance;

    private final Handler main = new Handler(Looper.getMainLooper());
    private final AtomicBoolean syncPending = new AtomicBoolean();

    private DisplayManager displays;
    private OverlayWindows overlays;
    private AppWatcher apps;
    private ScreenCapture captures;  // null avant Android 11.
    private volatile NodeClicker clicker;  // null si aucun curseur n'utilise le clic direct.
    // Les fins de geste ont leur propre thread : la cadence ne dépend pas de l'affichage.
    private HandlerThread gestureThread;
    private Handler gestures;

    private final DisplayManager.DisplayListener displayListener =
            new DisplayManager.DisplayListener() {
                @Override
                public void onDisplayAdded(int id) {}

                @Override
                public void onDisplayRemoved(int id) {}

                @Override
                public void onDisplayChanged(int id) {
                    if (id == Display.DEFAULT_DISPLAY) updateScreen();
                }
            };

    private final BroadcastReceiver screenOff = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            NativeBridge.stopClicking();
        }
    };

    static ClickService instance() {
        return instance;
    }

    // --- Cycle de vie ---

    @Override
    protected void onServiceConnected() {
        overlays = new OverlayWindows(this, main);
        apps = new AppWatcher(this, main);
        if (Build.VERSION.SDK_INT >= 30) captures = new ScreenCapture(this);
        displays = (DisplayManager) getSystemService(DISPLAY_SERVICE);
        displays.registerDisplayListener(displayListener, main);
        registerReceiver(screenOff, new IntentFilter(Intent.ACTION_SCREEN_OFF));
        gestureThread = new HandlerThread("helix-gestes");
        gestureThread.start();
        gestures = new Handler(gestureThread.getLooper());
        instance = this;
        NativeBridge.readAnimationSetting();
        updateScreen();
        NativeBridge.setServiceConnected(true);
    }

    @Override
    public boolean onUnbind(Intent intent) {
        if (instance == this) {
            instance = null;
            NativeBridge.setServiceConnected(false);
            main.removeCallbacksAndMessages(null);
            displays.unregisterDisplayListener(displayListener);
            unregisterReceiver(screenOff);
            overlays.clear();
            if (captures != null) captures.stop();
            if (clicker != null) clicker.stop();
            clicker = null;
            gestureThread.quitSafely();
        }
        return false;
    }

    @Override
    public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        if (instance == this) updateScreen();
    }

    @Override
    public void onAccessibilityEvent(AccessibilityEvent event) {
        // Le seul type demandé, et seulement entre watchApps(true) et watchApps(false).
        if (instance == this
                && event.getEventType() == AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED) {
            apps.onWindowOpened(event);
        }
    }

    @Override
    public void onInterrupt() {}

    /** L'écran entier, même quand l'écran principal de Helix n'en occupe qu'une moitié. */
    @SuppressWarnings("deprecation")  // getRealMetrics : la seule qui couvre toutes les versions.
    private void updateScreen() {
        Display display = displays.getDisplay(Display.DEFAULT_DISPLAY);
        if (display == null) return;
        DisplayMetrics metrics = new DisplayMetrics();
        display.getRealMetrics(metrics);
        Rect cutout = new Rect();
        if (Build.VERSION.SDK_INT >= 29) {
            DisplayCutout shape = display.getCutout();
            if (shape != null) {
                cutout.set(shape.getSafeInsetLeft(), shape.getSafeInsetTop(),
                        shape.getSafeInsetRight(), shape.getSafeInsetBottom());
            }
        }
        NativeBridge.setScreen(metrics.widthPixels, metrics.heightPixels, cutout.left, cutout.top,
                cutout.right, cutout.bottom, getResources().getDisplayMetrics().density);
    }

    // --- Demandes du C++, depuis n'importe quel thread ---

    /** Regroupe les demandes : une seule mise à jour par passage dans la boucle principale. */
    void requestSync() {
        if (syncPending.compareAndSet(false, true)) main.post(this::sync);
    }

    private void sync() {
        syncPending.set(false);
        if (instance != this) return;
        try {
            overlays.show(NativeBridge.windows());
        } catch (WindowManager.BadTokenException disabled) {
            // Service désactivé à l'instant : onUnbind() arrive et range tout.
            Log.w("Helix", "Fenêtres refusées", disabled);
        }
    }

    /**
     * points : x, y de tous les points, un appui après l'autre ;
     * strokes : début et durée en millisecondes, puis nombre de points, par appui.
     */
    boolean dispatch(long id, float[] points, int[] strokes) {
        try {
            GestureDescription.Builder gesture = new GestureDescription.Builder();
            int at = 0;
            for (int i = 0; i < strokes.length; i += 3) {
                Path path = new Path();
                path.moveTo(points[at], points[at + 1]);
                int end = at + 2 * strokes[i + 2];
                for (at += 2; at < end; at += 2) path.lineTo(points[at], points[at + 1]);
                gesture.addStroke(
                        new GestureDescription.StrokeDescription(path, strokes[i], strokes[i + 1]));
            }
            return dispatchGesture(gesture.build(), new GestureResultCallback() {
                @Override
                public void onCompleted(GestureDescription description) {
                    NativeBridge.gestureFinished(id, true);
                }

                @Override
                public void onCancelled(GestureDescription description) {
                    // Android 11 ne distingue pas nos gestes du vrai doigt (voir NativeView) : là,
                    // seul un geste annulé montre que l'utilisateur touche l'écran.
                    if (Build.VERSION.SDK_INT == 30) NativeBridge.userTouched();
                    NativeBridge.gestureFinished(id, false);
                }
            }, gestures);
        } catch (IllegalArgumentException | IllegalStateException refused) {
            // Hors des limites de GestureDescription, qui changent selon la version d'Android.
            Log.w("Helix", "Geste refusé", refused);
            return false;
        }
    }

    void directClick(int cursor, float x, float y, int delayMs) {
        NodeClicker current = clicker;
        if (current != null) {
            current.click(cursor, (int) x, (int) y, delayMs);
        } else {
            NativeBridge.directFinishedLater(cursor,
                    CAN_CLICK_NODES ? NodeClicker.NO_ANSWER : NodeClicker.NOTHING_THERE);
        }
    }

    /** Helix ne voit les fenêtres des autres applis qu'entre setNodeAccess(true) et (false). */
    synchronized void setNodeAccess(boolean on) {
        if (!CAN_CLICK_NODES || on == (clicker != null)) return;
        if (on) {
            showOtherWindows(true);
            clicker = new NodeClicker(this);
        } else {
            clicker.stop();
            clicker = null;
            showOtherWindows(false);
        }
    }

    /** Android ne prévient Helix des changements d'appli que tant qu'une config en dépend. */
    synchronized void watchApps(boolean on) {
        AccessibilityServiceInfo info = getServiceInfo();
        if (info == null) return;  // Service en train de se couper.
        info.eventTypes = on ? AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED : 0;
        setServiceInfo(info);
    }

    void askAppInFront() {
        apps.ask();
    }

    private void showOtherWindows(boolean on) {
        AccessibilityServiceInfo info = getServiceInfo();
        if (info == null) return;  // Service en train de se couper.
        int flag = AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;
        info.flags = on ? info.flags | flag : info.flags & ~flag;
        setServiceInfo(info);  // Vide aussi ce qu'Android gardait en mémoire de ces fenêtres.
    }

    void watchScreen(boolean on) {
        if (captures != null) captures.watch(on);
    }

    void saveScreenshot(int quality) {
        if (captures != null) {
            captures.save(quality);
        } else {
            main.post(() -> NativeBridge.screenshotDone(false));
        }
    }

    void captureForPick(boolean withText) {
        if (captures != null) {
            captures.pick(withText);
        } else {
            main.post(() -> NativeBridge.pickCaptured(null));
        }
    }
}
