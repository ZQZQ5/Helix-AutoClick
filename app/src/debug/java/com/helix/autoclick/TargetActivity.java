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
        } else {
            setContentView(target);
            target.restart(intent);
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
