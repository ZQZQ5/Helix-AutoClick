package com.helix.autoclick;

import android.accessibilityservice.AccessibilityService;
import android.graphics.Rect;
import android.graphics.Region;
import android.os.Build;
import android.os.SystemClock;
import android.util.Log;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityWindowInfo;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.ConcurrentMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.RejectedExecutionException;

/**
 * Clique sur les boutons des applis sans toucher l'écran : cherche celui qui est sous un curseur,
 * puis lui demande de s'activer. Existe seulement tant qu'un curseur en a besoin.
 *
 * Chaque question attend l'appli visée, jusqu'à 5 s si elle est bloquée. D'où un thread par
 * demande en cours : comme un curseur n'en a qu'une, une appli bloquée ne retient que les
 * curseurs posés sur elle, et le nombre de threads suit celui des curseurs.
 */
final class NodeClicker {
    // Mêmes valeurs que helix::DirectResult.
    static final int CLICKED = 0;
    static final int NOTHING_THERE = 1;
    static final int NO_ANSWER = 2;

    // Un « non » aussi lent veut dire qu'Android a cessé d'attendre l'appli.
    private static final long SLOW_MS = 1000;
    // Ensuite on cherche de nouveau : le bouton a pu être recouvert dans sa propre fenêtre.
    private static final long TRUST_MS = 1000;
    // Pour ne pas parcourir sans fin une page web géante.
    private static final int MAX_NODES = 1000;

    private final AccessibilityService service;
    private final ExecutorService threads =
            Executors.newCachedThreadPool(work -> new Thread(work, "helix-boutons"));
    private final ConcurrentMap<Integer, Request> pending = new ConcurrentHashMap<>();
    // Par curseur. Un bouton en est retiré le temps du clic : il n'a jamais deux propriétaires.
    private final ConcurrentMap<Integer, Button> buttons = new ConcurrentHashMap<>();
    private volatile boolean stopped;

    NodeClicker(AccessibilityService service) {
        this.service = service;
    }

    /** Tout thread. Rend la main tout de suite ; répond une fois, par directFinished(). */
    void click(int cursor, int x, int y, long delayMs) {
        Request request = new Request(cursor, x, y, delayMs);
        if (pending.putIfAbsent(cursor, request) != null) {
            NativeBridge.directFinishedLater(cursor, NO_ANSWER);
            return;
        }
        boolean started = false;
        try {
            threads.execute(request);
            started = true;
        } catch (RejectedExecutionException justStopped) {
            // Répondu ci-dessous.
        } finally {
            if (!started) abandon(request);
        }
    }

    /** Sans effet si quelqu'un d'autre a déjà répondu à cette demande. */
    private void abandon(Request request) {
        if (pending.remove(request.cursor, request)) {
            NativeBridge.directFinishedLater(request.cursor, NO_ANSWER);
        }
    }

    /** Répond à tout ce qui attend encore ; un thread retenu par une appli finira en silence. */
    void stop() {
        stopped = true;
        threads.shutdownNow();
        for (Request request : pending.values()) abandon(request);
        for (Integer cursor : buttons.keySet()) forget(cursor);
    }

    private final class Request implements Runnable {
        final int cursor;
        final int x;
        final int y;
        final long delayMs;

        Request(int cursor, int x, int y, long delayMs) {
            this.cursor = cursor;
            this.x = x;
            this.y = y;
            this.delayMs = delayMs;
        }

        @Override
        public void run() {
            int result = NO_ANSWER;
            try {
                if (delayMs > 0) Thread.sleep(delayMs);
                result = clickNow(this);
            } catch (InterruptedException stoppedWhileWaiting) {
                // stop() a déjà répondu.
            } catch (RuntimeException failed) {
                Log.w("Helix", "Clic direct abandonné", failed);
            } finally {
                if (pending.remove(cursor, this)) NativeBridge.directFinished(cursor, result);
            }
        }
    }

    private int clickNow(Request request) {
        Button button = buttonFor(request);
        if (button == null) return NOTHING_THERE;
        if (stopped) {
            release(button.node);
            return NO_ANSWER;
        }
        long askedAt = SystemClock.uptimeMillis();
        if (button.node.performAction(AccessibilityNodeInfo.ACTION_CLICK)) {
            buttons.put(request.cursor, button);
            if (stopped) forget(request.cursor);  // stop() est peut-être passé juste avant.
            return CLICKED;
        }
        release(button.node);
        return isSlow(askedAt) ? NO_ANSWER : NOTHING_THERE;
    }

    private void forget(int cursor) {
        Button button = buttons.remove(cursor);
        if (button != null) release(button.node);
    }

    // --- Trouver le bouton ---

    private static final class Button {
        final AccessibilityNodeInfo node;
        final int window;
        final long foundAt = SystemClock.uptimeMillis();

        Button(AccessibilityNodeInfo node, int window) {
            this.node = node;
            this.window = window;
        }
    }

    /** L'appli n'a pas répondu, ce qu'Android ne distingue pas d'un « non ». */
    private static final class NotAnswering extends RuntimeException {
        private static final long serialVersionUID = 1;

        NotAnswering() {
            super("L'appli ne répond pas");
        }
    }

    /** Le bouton du clic précédent s'il est toujours là, sinon celui qu'une recherche trouve. */
    private Button buttonFor(Request request) {
        Button known = buttons.remove(request.cursor);
        AccessibilityWindowInfo window = windowAt(request.x, request.y);
        Button button = null;
        if (window != null) {
            if (known != null && known.window == window.getId() && isStillThere(known, request)) {
                button = known;
            } else {
                button = findIn(window, request.x, request.y);
            }
            release(window);
        }
        if (known != null && known != button) release(known.node);
        return button;
    }

    private static boolean isStillThere(Button button, Request request) {
        long askedAt = SystemClock.uptimeMillis();
        if (askedAt - button.foundAt >= TRUST_MS) return false;
        if (!button.node.refresh()) {
            if (isSlow(askedAt)) throw new NotAnswering();
            return false;
        }
        return covers(button.node, request.x, request.y) && button.node.isClickable()
                && button.node.isEnabled();
    }

    /**
     * La fenêtre qu'un doigt toucherait, ou null. Celles de Helix sont des fenêtres
     * d'accessibilité, sauf l'écran principal, où rien n'est cliquable de cette façon.
     */
    private AccessibilityWindowInfo windowAt(int x, int y) {
        AccessibilityWindowInfo top = null;
        for (AccessibilityWindowInfo window : service.getWindows()) {  // De haut en bas.
            boolean overlay =
                    window.getType() == AccessibilityWindowInfo.TYPE_ACCESSIBILITY_OVERLAY;
            if (top == null && !overlay && covers(window, x, y)) {
                top = window;
            } else {
                release(window);
            }
        }
        return top;
    }

    private static Button findIn(AccessibilityWindowInfo window, int x, int y) {
        long askedAt = SystemClock.uptimeMillis();
        AccessibilityNodeInfo root = window.getRoot();
        if (root == null) {
            if (isSlow(askedAt)) throw new NotAnswering();
            return null;
        }
        AccessibilityNodeInfo node = new Search(x, y).deepestClickable(root);
        if (node != root) release(root);
        if (node == null) return null;
        // Un bouton désactivé arrête un doigt : ne pas cliquer à sa place sur ce qui l'entoure.
        if (!node.isEnabled()) {
            release(node);
            return null;
        }
        return new Button(node, window.getId());
    }

    private static final class Search {
        final int x;
        final int y;
        int nodesLeft = MAX_NODES;

        Search(int x, int y) {
            this.x = x;
            this.y = y;
        }

        /** Peut renvoyer `node` lui-même, qui reste à libérer par l'appelant dans tous les cas. */
        AccessibilityNodeInfo deepestClickable(AccessibilityNodeInfo node) {
            AccessibilityNodeInfo found = null;
            for (AccessibilityNodeInfo child : childrenUnderPoint(node)) {
                if (found == null) found = deepestClickable(child);
                if (found != child) release(child);
            }
            return found == null && node.isClickable() ? node : found;
        }

        /** Du dessus vers le dessous, comme un doigt les rencontrerait. */
        private List<AccessibilityNodeInfo> childrenUnderPoint(AccessibilityNodeInfo node) {
            List<AccessibilityNodeInfo> children = new ArrayList<>();
            for (int i = node.getChildCount() - 1; i >= 0 && nodesLeft > 0; i--, nodesLeft--) {
                long askedAt = SystemClock.uptimeMillis();
                AccessibilityNodeInfo child = node.getChild(i);
                if (child == null) {
                    if (isSlow(askedAt)) throw new NotAnswering();
                } else if (covers(child, x, y)) {
                    children.add(child);
                } else {
                    release(child);
                }
            }
            Collections.sort(children, (a, b) ->
                    Integer.compare(b.getDrawingOrder(), a.getDrawingOrder()));
            return children;
        }
    }

    private static boolean covers(AccessibilityNodeInfo node, int x, int y) {
        Rect bounds = new Rect();
        node.getBoundsInScreen(bounds);
        return bounds.contains(x, y) && node.isVisibleToUser();
    }

    private static boolean covers(AccessibilityWindowInfo window, int x, int y) {
        if (Build.VERSION.SDK_INT >= 30) {
            Region touchable = new Region();
            window.getRegionInScreen(touchable);
            return touchable.contains(x, y);
        }
        Rect bounds = new Rect();
        window.getBoundsInScreen(bounds);
        return bounds.contains(x, y);
    }

    private static boolean isSlow(long askedAt) {
        return SystemClock.uptimeMillis() - askedAt >= SLOW_MS;
    }

    // Depuis Android 13, le ramasse-miettes s'en charge.

    @SuppressWarnings("deprecation")
    private static void release(AccessibilityNodeInfo node) {
        if (Build.VERSION.SDK_INT < 33) node.recycle();
    }

    private static void release(AccessibilityWindowInfo window) {
        if (Build.VERSION.SDK_INT < 33) window.recycle();
    }
}
