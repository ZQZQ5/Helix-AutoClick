package com.helix.autoclick;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.os.Handler;
import android.util.Log;

import com.google.android.gms.tasks.Tasks;
import com.google.mlkit.common.MlKit;
import com.google.mlkit.vision.common.InputImage;
import com.google.mlkit.vision.text.Text;
import com.google.mlkit.vision.text.TextRecognition;
import com.google.mlkit.vision.text.TextRecognizer;
import com.google.mlkit.vision.text.latin.TextRecognizerOptions;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;

/**
 * Lit le texte d'une image, avec l'outil de Google livré dans l'appli. Il n'a pas d'accès en C++. Tout ce
 * qui suit la lecture, retrouver un texte ou comprendre un nombre, est dans core/screen_text.
 *
 * L'outil envoie à Google des statistiques d'utilisation, jamais l'image ni le texte. Il n'est donc mis
 * en route qu'à la première lecture : qui ne s'en sert pas n'envoie rien.
 */
final class TextReader {
    private static final long TIMEOUT_MS = 5000;
    private static final long IDLE_MS = 60_000;  // Sans lecture, rend la mémoire du modèle.

    private static boolean started;  // Une fois par processus.

    private final Context context;
    private final Handler handler;
    private final Runnable closeIdle = this::close;
    private TextRecognizer recognizer;

    /** Ce qui a été lu. Cinq entiers par mot : sa ligne, gauche, haut, droite, bas. */
    static final class Found {
        final String[] words;
        final int[] places;

        Found(String[] words, int[] places) {
            this.words = words;
            this.places = places;
        }
    }

    /** handler : celui du thread qui appellera read() et close(). */
    TextReader(Context context, Handler handler) {
        this.context = context.getApplicationContext();
        this.handler = handler;
    }

    /** Bloque le temps de lire. area : gauche, haut, largeur, hauteur ; null pour tout. */
    Found read(Bitmap image, int[] area) {
        handler.removeCallbacks(closeIdle);
        Bitmap part = image;
        boolean mayRecycle = true;
        try {
            if (recognizer == null) recognizer = open();
            if (area != null) {
                part = Bitmap.createBitmap(image, area[0], area[1], area[2], area[3]);
            }
            Text text = Tasks.await(recognizer.process(InputImage.fromBitmap(part, 0)),
                    TIMEOUT_MS, TimeUnit.MILLISECONDS);
            return found(text, area == null ? 0 : area[0], area == null ? 0 : area[1]);
        } catch (TimeoutException slow) {
            mayRecycle = false;  // Encore en cours de lecture.
            Log.w("Helix", "Lecture trop longue", slow);
        } catch (Exception | LinkageError failed) {
            Log.w("Helix", "Texte illisible", failed);
        } finally {
            if (part != image && mayRecycle) part.recycle();
            handler.postDelayed(closeIdle, IDLE_MS);
        }
        return null;
    }

    void close() {
        handler.removeCallbacks(closeIdle);
        if (recognizer != null) recognizer.close();
        recognizer = null;
    }

    private TextRecognizer open() {
        synchronized (TextReader.class) {
            if (!started) MlKit.initialize(context);
            started = true;
        }
        return TextRecognition.getClient(TextRecognizerOptions.DEFAULT_OPTIONS);
    }

    private static Found found(Text text, int left, int top) {
        List<String> words = new ArrayList<>();
        List<int[]> boxes = new ArrayList<>();
        int line = 0;
        for (Text.TextBlock block : text.getTextBlocks()) {
            for (Text.Line each : block.getLines()) {
                for (Text.Element word : each.getElements()) {
                    Rect box = word.getBoundingBox();
                    if (box == null) continue;
                    words.add(word.getText());
                    boxes.add(new int[] {line, left + box.left, top + box.top, left + box.right,
                            top + box.bottom});
                }
                line++;
            }
        }
        int[] places = new int[5 * boxes.size()];
        for (int i = 0; i < boxes.size(); i++) System.arraycopy(boxes.get(i), 0, places, 5 * i, 5);
        return new Found(words.toArray(new String[0]), places);
    }
}
