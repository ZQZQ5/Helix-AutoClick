package com.helix.autoclick;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;

import java.util.Locale;
import java.util.Random;

/**
 * Cible pour les essais sur téléphone, absente des versions publiées. Trois boutons de couleur, l'un
 * sous l'autre : chacun disparaît un peu après avoir été touché, comme dans un jeu, puis revient. Un
 * second clic avant qu'il disparaisse est un clic de trop.
 *
 * adb shell am start -n com.helix.autoclick/.TargetActivity --ei reaction 200
 * adb logcat -s HelixCible
 *
 * Avec --ez metronome true : un flash blanc et un bip au même instant, chaque seconde, et une barre qui
 * avance sans cesse, pour vérifier les images, le son et les pauses d'une vidéo.
 *
 * Avec --ez moving true : un bouton « Récupérer » qui saute ailleurs après chaque clic, dans un décor
 * chargé, à côté d'un « Acheter » de même forme, pour la recherche d'image. En haut, un compteur d'or
 * monte sans cesse, et « Acheter » le remet à zéro : pour la lecture de texte et de nombres.
 * Avec --ez popup true en plus : une fenêtre « Bravo » surgit de temps en temps, à fermer par sa croix, puis
 * « Oui » : pour les scénarios.
 */
public final class TargetActivity extends Activity {
    private static final int[] COLORS = {0xFFD87330, 0xFFDBD0BD, 0xFF2F7DE1};

    private Target target;
    private Metronome metronome;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        target = new Target(this);
        setContentView(target);
        open(getIntent());
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        open(intent);
    }

    @Override
    protected void onStop() {
        super.onStop();
        if (metronome != null) metronome.stop();
    }

    private void open(Intent intent) {
        if (metronome != null) metronome.stop();
        metronome = null;
        if (intent.getBooleanExtra("metronome", false)) {
            metronome = new Metronome(this);
            setContentView(metronome);
        } else if (intent.getBooleanExtra("moving", false)) {
            setContentView(new Moving(this, intent.getBooleanExtra("popup", false)));
        } else {
            setContentView(target);
            target.restart(intent);
        }
    }

    private static final class Moving extends View {
        private static final int WIDTH = 420;
        private static final int HEIGHT = 140;

        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Random random = new Random(3);
        private final float[] scenery = new float[5 * 160];
        private int x = 330;
        private int y = 700;
        private boolean shown = true;
        private long shownAt = SystemClock.uptimeMillis();
        private int hits;
        private int decoys;
        private int others;
        private long waited;
        private long goldSince = SystemClock.uptimeMillis();

        private long gold() {
            return (SystemClock.uptimeMillis() - goldSince) / 4;  // 250 par seconde.
        }

        // La fenêtre « Bravo » : 0 cachée, 1 avec sa croix, 2 « Sûr ? » avec « Oui ».
        private int popup;
        private int popupsClosed;
        private int popupErrors;

        Moving(Context context, boolean popups) {
            super(context);
            if (popups) postDelayed(this::showPopup, 4000);
            for (int i = 0; i < scenery.length; i++) scenery[i] = random.nextFloat();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            canvas.drawColor(0xFF28402E);
            for (int i = 0; i < scenery.length; i += 5) {
                paint.setColor(0xFF000000 | (int) (scenery[i] * 0xFFFFFF));
                float left = scenery[i + 1] * getWidth();
                float top = scenery[i + 2] * getHeight();
                canvas.drawRoundRect(left, top, left + 40 + scenery[i + 3] * 200,
                        top + 40 + scenery[i + 4] * 200, 24, 24, paint);
            }
            button(canvas, 330, 2050, "Acheter");
            paint.setColor(0xFF1A1A22);
            canvas.drawRoundRect(20, 150, 480, 250, 20, 20, paint);
            paint.setColor(0xFFFFE070);
            paint.setTextSize(52);
            paint.setTextAlign(Paint.Align.LEFT);
            canvas.drawText("Or : " + String.format(Locale.FRANCE, "%,d", gold()), 50, 218, paint);
            if (popup > 0) drawPopup(canvas);
            postInvalidateDelayed(100);
            if (shown) button(canvas, x, y, "Récupérer");
        }

        private void showPopup() {
            popup = 1;
            invalidate();
        }

        private void drawPopup(Canvas canvas) {
            paint.setColor(0xFFF4F4FA);
            canvas.drawRoundRect(140, 700, 940, 1300, 40, 40, paint);
            paint.setColor(0xFF202030);
            paint.setTextSize(80);
            paint.setTextAlign(Paint.Align.CENTER);
            canvas.drawText(popup == 1 ? "Bravo" : "Fermer ?", 540, 860, paint);
            if (popup == 1) {
                paint.setColor(0xFFE03A4A);
                canvas.drawCircle(540, 1130, 70, paint);
                paint.setColor(0xFFFFFFFF);
                paint.setStrokeWidth(14);
                canvas.drawLine(510, 1100, 570, 1160, paint);
                canvas.drawLine(570, 1100, 510, 1160, paint);
            } else {
                button(canvas, 330, 1080, "Oui");
            }
        }

        /** Tout toucher hors de la croix, puis de « Oui », est une erreur du scénario. */
        private void touchPopup(float x, float y) {
            boolean right = popup == 1 ? Math.hypot(x - 540, y - 1130) < 75
                    : x > 330 && x < 330 + WIDTH && y > 1080 && y < 1080 + HEIGHT;
            if (!right) {
                popupErrors++;
            } else if (popup == 1) {
                popup = 2;
            } else {
                popup = 0;
                popupsClosed++;
                postDelayed(this::showPopup, 5000);
            }
            Log.i("HelixCible", "popups fermees=" + popupsClosed + " erreurs=" + popupErrors);
            invalidate();
        }

        private void button(Canvas canvas, int left, int top, String word) {
            paint.setColor(0xFF7A4A10);
            canvas.drawRoundRect(left, top, left + WIDTH, top + HEIGHT, 36, 36, paint);
            paint.setColor(0xFFF0A030);
            canvas.drawRoundRect(left + 8, top + 8, left + WIDTH - 8, top + HEIGHT - 8, 30, 30, paint);
            paint.setColor(0xFFFFFFFF);
            paint.setTextSize(58);
            paint.setTextAlign(Paint.Align.CENTER);
            canvas.drawText(word, left + WIDTH / 2f, top + HEIGHT / 2f + 20, paint);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            if (event.getActionMasked() != MotionEvent.ACTION_DOWN) return true;
            if (popup > 0) {
                touchPopup(event.getX(), event.getY());
                return true;
            }
            float dx = event.getX() - x;
            float dy = event.getY() - y;
            boolean onDecoy = event.getX() > 330 && event.getX() < 330 + WIDTH
                    && event.getY() > 2050 && event.getY() < 2050 + HEIGHT;
            if (shown && dx >= 0 && dx < WIDTH && dy >= 0 && dy < HEIGHT) {
                hits++;
                waited += SystemClock.uptimeMillis() - shownAt;
                shown = false;
                Log.i("HelixCible", "touche en " + (int) dx + "," + (int) dy);
                postDelayed(() -> {
                    x = 20 + random.nextInt(getWidth() - WIDTH - 40);
                    y = 280 + random.nextInt(1080);  // Jamais sous le panneau de Helix.
                    shown = true;
                    shownAt = SystemClock.uptimeMillis();
                    invalidate();
                }, 400);
                postDelayed(this::invalidate, 60);
            } else if (onDecoy) {
                decoys++;
                Log.i("HelixCible", "achat avec " + gold() + " d'or");
                goldSince = SystemClock.uptimeMillis();
            } else {
                others++;
            }
            Log.i("HelixCible", "bilan bons=" + hits + " faux_bouton=" + decoys + " ailleurs="
                    + others + " attente_moyenne=" + (hits > 0 ? waited / hits : 0) + " ms");
            return true;
        }
    }

    private static final class Metronome extends View {
        private static final int RATE = 48_000;
        private static final int BEEP_MS = 100;

        private final Paint paint = new Paint();
        private final AudioTrack track;
        private boolean playing = true;

        Metronome(Context context) {
            super(context);
            // Une seconde de son en boucle : un bip, puis le silence.
            short[] second = new short[RATE];
            for (int i = 0; i < RATE * BEEP_MS / 1000; i++) {
                second[i] = (short) (6000 * Math.sin(2 * Math.PI * 1000 * i / RATE));
            }
            track = new AudioTrack.Builder()
                    .setAudioAttributes(new AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_MEDIA).build())
                    .setAudioFormat(new AudioFormat.Builder().setSampleRate(RATE)
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO).build())
                    .setTransferMode(AudioTrack.MODE_STATIC)
                    .setBufferSizeInBytes(second.length * 2)
                    .build();
            track.write(second, 0, second.length);
            track.setLoopPoints(0, RATE, -1);
            track.play();
        }

        void stop() {
            if (!playing) return;
            playing = false;
            track.release();
        }

        @Override
        protected void onDraw(Canvas canvas) {
            if (!playing) return;
            // La position du son entendu fait foi, pour que le flash tombe avec le bip.
            int at = track.getPlaybackHeadPosition() % RATE;
            canvas.drawColor(at < RATE * BEEP_MS / 1000 ? 0xFFFFFFFF : 0xFF101012);
            paint.setColor(0xFFD87330);
            canvas.drawRect(0, getHeight() * 0.8f, getWidth() * (at / (float) RATE),
                    getHeight() * 0.85f, paint);
            postInvalidateOnAnimation();
        }
    }

    private static final class Target extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Random random = new Random(7);
        private final boolean[] shown = new boolean[COLORS.length];
        private final long[] touchedAt = new long[COLORS.length];  // 0 : pas encore touché.
        private final int[] rounds = new int[COLORS.length];
        private final int[] extras = new int[COLORS.length];
        private final int[] missed = new int[COLORS.length];
        private int reaction;
        private int session;

        Target(Context context) {
            super(context);
        }

        void restart(Intent intent) {
            reaction = intent.getIntExtra("reaction", 200);
            session++;
            for (int i = 0; i < COLORS.length; i++) {
                shown[i] = false;
                rounds[i] = extras[i] = missed[i] = 0;
                appearLater(i);
            }
            Log.i("HelixCible", "debut reaction=" + reaction);
            invalidate();
        }

        private void appearLater(int i) {
            int mine = session;
            postDelayed(() -> {
                if (mine != session) return;
                shown[i] = true;
                touchedAt[i] = 0;
                invalidate();
            }, 700 + random.nextInt(600));
        }

        @Override
        protected void onDraw(Canvas canvas) {
            canvas.drawColor(0xFF101012);
            float height = getHeight() / (float) COLORS.length;
            for (int i = 0; i < COLORS.length; i++) {
                paint.setColor(shown[i] ? COLORS[i] : 0xFF26262A);
                canvas.drawRect(40, i * height + 40, getWidth() - 40, (i + 1) * height - 40, paint);
            }
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            if (event.getActionMasked() != MotionEvent.ACTION_DOWN
                    && event.getActionMasked() != MotionEvent.ACTION_POINTER_DOWN) {
                return true;
            }
            float y = event.getY(event.getActionIndex());
            int i = Math.min(COLORS.length - 1, (int) (y * COLORS.length / getHeight()));
            long now = SystemClock.uptimeMillis();
            if (!shown[i]) {
                missed[i]++;
            } else if (touchedAt[i] == 0) {
                touchedAt[i] = now;
                rounds[i]++;
                int mine = session;
                postDelayed(() -> {
                    if (mine != session) return;
                    shown[i] = false;
                    invalidate();
                    appearLater(i);
                }, reaction);
            } else {
                extras[i]++;
                Log.i("HelixCible", "double bouton=" + i + " apres=" + (now - touchedAt[i]));
            }
            Log.i("HelixCible", "bilan bouton=" + i + " apparitions=" + rounds[i] + " doubles="
                    + extras[i] + " dans_le_vide=" + missed[i]);
            return true;
        }
    }
}
