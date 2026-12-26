package com.helix.autoclick;

import android.annotation.SuppressLint;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.hardware.HardwareBuffer;
import android.media.AudioRecord;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.SparseArray;
import android.view.HapticFeedbackConstants;
import android.view.Surface;

import java.io.File;

/** Seul point de passage entre Android et le C++ (voir android/jni_bridge.cpp). */
final class NativeBridge {
    // Mêmes valeurs que dans app/platform.h. Les curseurs commencent à FIRST_CURSOR,
    // suivis, bien plus loin, des arrivées de leurs glissements.
    static final int HOME = 0;
    static final int PANEL = 1;
    static final int MENU = 2;
    static final int FIRST_CURSOR = 100;

    // Mêmes valeurs que helix::TouchAction.
    static final int TOUCH_DOWN = 0;
    static final int TOUCH_MOVE = 1;
    static final int TOUCH_UP = 2;
    static final int TOUCH_CANCEL = 3;

    static final int LOSSLESS = 100;  // helix::kLossless

    // Mêmes valeurs que helix::App::RecordingEnd.
    static final int RECORDING_SAVED = 0;
    static final int RECORDING_CANCELLED = 1;
    static final int RECORDING_FAILED = 2;

    private static final SparseArray<NativeView> views = new SparseArray<>();
    // Mêmes valeurs que helix::Font.
    private static final String[] FONTS = {"Inter-Regular.otf", "Inter-SemiBold.otf",
            "JetBrainsMono-Regular.ttf", "JetBrainsMono-SemiBold.ttf"};
    private static final Typeface[] typefaces = new Typeface[FONTS.length];
    private static final Handler main = new Handler(Looper.getMainLooper());
    @SuppressLint("StaticFieldLeak")  // Contexte de l'application : vit autant que le processus.
    private static Context context;
    @SuppressLint("StaticFieldLeak")
    private static Updater updater;

    static {
        System.loadLibrary("helix");
    }

    private NativeBridge() {}

    static void start(Context applicationContext) {
        context = applicationContext;
        updater = new Updater(context);
        for (int i = 0; i < FONTS.length; i++) {
            typefaces[i] = Typeface.createFromAsset(context.getAssets(), "fonts/" + FONTS[i]);
        }
        init(new File(context.getFilesDir(), "settings.txt").getPath(),
                context.getString(R.string.language));
    }

    static Updater updater() {
        return updater;
    }

    /** Suit « Supprimer les animations ». Lu dans les réglages : marche sans aucune fenêtre. */
    static void readAnimationSetting() {
        setAnimated(Settings.Global.getFloat(context.getContentResolver(),
                Settings.Global.ANIMATOR_DURATION_SCALE, 1) != 0);
    }

    static synchronized void attach(NativeView view) {
        views.put(view.surface, view);
    }

    static synchronized void detach(NativeView view) {
        if (views.get(view.surface) == view) views.remove(view.surface);
    }

    private static synchronized NativeView view(int surface) {
        return views.get(surface);
    }

    // --- Java vers C++ ---

    /** language : « fr » ou « en ». Sert tant que l'utilisateur n'a pas choisi. */
    private static native void init(String configPath, String language);

    static native void setServiceConnected(boolean connected);

    static native void setScreen(int width, int height, int cutoutLeft, int cutoutTop,
            int cutoutRight, int cutoutBottom, float density);

    static native void setHomeInsets(int left, int top, int right, int bottom);

    private static native void setAnimated(boolean animate);

    static native void stopClicking();

    /**
     * Les fenêtres flottantes, du dessous vers le dessus. Huit entiers chacune : surface, x, y,
     * largeur, hauteur, touchable, opacité en %, garde l'écran allumé.
     */
    static native int[] windows();

    /** Renvoie true s'il faut redessiner à la prochaine image. */
    static native boolean draw(int surface, Bitmap bitmap, float density, float fontScale);

    static native void touch(int surface, int action, float x, float y, float screenX,
            float screenY);

    /** Depuis n'importe quel thread. */
    static native void gestureFinished(long id, boolean completed);

    /** Depuis n'importe quel thread. result : une des constantes de NodeClicker. */
    static native void directFinished(int cursor, int result);

    /** Depuis n'importe quel thread. Un vrai doigt vient de se poser hors de Helix. */
    static native void userTouched();

    /** Thread principal, après callBack(). */
    private static native void called();

    /** Depuis n'importe quel thread. requestedAtNanos : System.nanoTime(). */
    static native void watchCaptured(Bitmap image, long requestedAtNanos);

    /** Thread principal. image vaut null si la capture a échoué. */
    static native void pickCaptured(Bitmap image);

    /**
     * Depuis n'importe quel thread. La partie d'une capture de cette taille où lire du texte :
     * gauche, haut, largeur, hauteur. null s'il n'y a rien à lire.
     */
    static native int[] textArea(int width, int height);

    /** Depuis n'importe quel thread. words et places : voir TextReader.Found. */
    static native void textRead(String[] words, int[] places, int width, int height,
            long requestedAtNanos);

    /** Thread principal, après pickCaptured() si le texte était demandé. null si c'est raté. */
    static native void pickRead(String[] words, int[] places);

    // Capture : les deux premières sur le thread principal, les deux autres sur n'importe lequel.

    /** L'image est prise, Helix peut réapparaître. */
    static native void screenshotTaken();

    static native void screenshotDone(boolean saved);

    /**
     * Écrit l'image, en PNG si quality vaut LOSSLESS, sinon en JPEG. dataSpace : une constante de
     * DataSpace. Renvoie false si cette mémoire graphique n'est pas lisible par le processeur :
     * passer alors par une copie.
     */
    static native boolean writeImage(HardwareBuffer screen, int dataSpace, int quality, int fd);

    static native boolean writeImage(Bitmap copy, int dataSpace, int quality, int fd);

    // Vidéo : thread principal, sauf finishRecorder().

    /**
     * Prend fd et le ferme. sound peut être null. Renvoie la surface où dessiner l'écran, et sa
     * taille dans size ; null si aucun encodeur ne convient.
     */
    static native Surface startRecorder(int fd, int width, int height, AudioRecord sound,
            int[] size);

    /** Renvoie false si la vidéo n'avance plus : il faut la terminer. */
    static native boolean recorderAlive();

    /** Bloque jusqu'à la fin du fichier. Renvoie false s'il n'est pas lisible. */
    static native boolean finishRecorder();

    static native void recordingStarted();

    /** end : RECORDING_SAVED, RECORDING_CANCELLED ou RECORDING_FAILED. */
    static native void recordingStopped(int end);

    /** L'écran principal vient au premier plan. */
    static native void homeOpened();

    /** Thread principal. Noms vides à l'accueil du téléphone et dans Helix. */
    static native void appInFront(String name, String label);

    // Mise à jour : thread principal.

    static native void releaseFound(String tag, String notes, String url, long size);

    /** GitHub n'a pas répondu, ou rien de lisible. */
    static native void updateSearchFailed();

    static native void updateDownloaded(long bytes);

    static native void updateInstalling();

    /** failed vaut false si l'utilisateur a renoncé. */
    static native void updateStopped(boolean failed);

    // --- C++ vers Java : appelées depuis n'importe quel thread ---

    static boolean dispatchGesture(long id, float[] points, int[] strokes) {
        ClickService service = ClickService.instance();
        return service != null && service.dispatch(id, points, strokes);
    }

    static void callBack() {
        main.post(NativeBridge::called);
    }

    static void syncWindows() {
        ClickService service = ClickService.instance();
        if (service != null) service.requestSync();
    }

    static void requestFrame(int surface) {
        NativeView view = view(surface);
        if (view != null) view.postInvalidateOnAnimation();
    }

    static void watchScreen(boolean on) {
        ClickService service = ClickService.instance();
        if (service != null) service.watchScreen(on);
    }

    static void captureForPick(boolean withText) {
        ClickService service = ClickService.instance();
        if (service != null) {
            service.captureForPick(withText);
        } else {
            main.post(() -> pickCaptured(null));
        }
    }

    static void takeScreenshot(int quality) {
        ClickService service = ClickService.instance();
        if (service != null) {
            service.saveScreenshot(quality);
        } else {
            main.post(() -> screenshotDone(false));
        }
    }

    /** sound : une des constantes de RecordService. */
    static void startRecording(int sound) {
        main.post(() -> RecordActivity.open(context, sound));
    }

    static void stopRecording() {
        main.post(RecordService::stop);
    }

    static void directClick(int cursor, float x, float y, int delayMs) {
        ClickService service = ClickService.instance();
        if (service != null) {
            service.directClick(cursor, x, y, delayMs);
        } else {
            directFinishedLater(cursor, NodeClicker.NO_ANSWER);
        }
    }

    /** Pour répondre sans clic. Jamais pendant directClick() : le moteur n'a pas repris la main. */
    static void directFinishedLater(int cursor, int result) {
        main.post(() -> directFinished(cursor, result));
    }

    static void setNodeAccess(boolean on) {
        ClickService service = ClickService.instance();
        if (service != null) service.setNodeAccess(on);
    }

    static String appVersion() {
        try {
            return context.getPackageManager().getPackageInfo(context.getPackageName(), 0)
                    .versionName;
        } catch (PackageManager.NameNotFoundException impossible) {
            throw new IllegalStateException(impossible);
        }
    }

    static void checkForUpdate() {
        main.post(updater::check);
    }

    static void installUpdate(String url, long size) {
        main.post(() -> updater.install(url, size));
    }

    static void openServiceSettings() {
        context.startActivity(new Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    /** « Autoriser les paramètres restreints » s'y trouve, dans le menu en haut à droite. */
    static void openAppInfo() {
        context.startActivity(new Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                Uri.fromParts("package", context.getPackageName(), null))
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    static void watchApps(boolean on) {
        ClickService service = ClickService.instance();
        if (service != null) service.watchApps(on);
    }

    static void askAppInFront() {
        ClickService service = ClickService.instance();
        if (service != null) service.askAppInFront();
    }

    static void openHome() {
        context.startActivity(new Intent(context, MainActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    static void hapticTick() {
        NativeView view = view(PANEL);
        if (view == null) view = view(HOME);
        if (view != null) view.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
    }

    /** Dessine le texte dans une des polices de FONTS. metrics reçoit {largeur, ligne de base}. */
    static Bitmap renderText(String text, float size, int font, float tracking,
            float[] metrics) {
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG);
        paint.setTextSize(size);
        paint.setTypeface(typefaces[font]);
        paint.setLetterSpacing(tracking);
        // Mêmes variantes de lettres que la feuille de style du site.
        paint.setFontFeatureSettings("'cv11', 'ss01'");
        Paint.FontMetrics lines = paint.getFontMetrics();
        float advance = paint.measureText(text);
        int baseline = (int) Math.ceil(-lines.top);
        int width = Math.max(1, (int) Math.ceil(advance) + 1);
        int height = Math.max(1, baseline + (int) Math.ceil(lines.bottom));
        Bitmap bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ALPHA_8);
        new Canvas(bitmap).drawText(text, 0, baseline, paint);
        metrics[0] = advance;
        metrics[1] = baseline;
        return bitmap;
    }
}
