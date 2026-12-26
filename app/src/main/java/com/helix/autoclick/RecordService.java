package com.helix.autoclick;

import android.annotation.SuppressLint;
import android.annotation.TargetApi;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioPlaybackCaptureConfiguration;
import android.media.AudioRecord;
import android.media.MediaRecorder;
import android.media.projection.MediaProjection;
import android.media.projection.MediaProjectionManager;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.Display;
import android.view.Surface;

import java.io.File;
import java.io.IOException;

/**
 * Le temps d'une vidéo : Android exige un service visible pour filmer l'écran. Il ouvre l'écran et le
 * son ; images, son et fichier sont traités par le C++ (android/screen_recorder.h).
 */
@TargetApi(29)
public final class RecordService extends Service {
    // Mêmes valeurs que helix::Sound.
    static final int SILENT = 0;
    static final int APPS = 1;
    static final int MICROPHONE = 2;

    private static final String ACTION_STOP = "com.helix.autoclick.STOP_RECORDING";
    private static final String CODE = "code";
    private static final String CONSENT = "consent";
    private static final String SOUND = "sound";
    private static final String CHANNEL = "recording";
    private static final int NOTIFICATION = 1;
    private static final int SAMPLE_RATE = 48_000;
    private static final long SPACE_TO_KEEP = 200L << 20;  // En octets.

    private static RecordService instance;  // Thread principal.

    private final Handler main = new Handler(Looper.getMainLooper());
    // Le chronomètre du panneau. Il fait aussi bouger l'écran : immobile, il ne serait pas filmé.
    private final Runnable tick = new Runnable() {
        @Override
        public void run() {
            if (!NativeBridge.recorderAlive() || lowOnSpace()) {
                end();  // Mieux vaut une vidéo plus courte qu'un fichier illisible.
                return;
            }
            NativeBridge.requestFrame(NativeBridge.PANEL);
            main.postDelayed(this, 1000);
        }
    };
    private final MediaProjection.Callback projectionEnd = new MediaProjection.Callback() {
        @Override
        public void onStop() {  // Arrêté par Android : sa puce, le verrouillage, un appel…
            end();
        }
    };

    private MediaProjection projection;
    private VirtualDisplay screen;
    private GalleryFile file;
    private boolean ending;

    static void start(Context context, int code, Intent consent, int sound) {
        context.startForegroundService(new Intent(context, RecordService.class)
                .putExtra(CODE, code).putExtra(CONSENT, consent).putExtra(SOUND, sound));
    }

    /** Thread principal. */
    static void stop() {
        if (instance != null) instance.end();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int id) {
        if (intent == null || ACTION_STOP.equals(intent.getAction())) {
            end();
            return START_NOT_STICKY;
        }
        if (instance != null) return START_NOT_STICKY;
        instance = this;
        try {
            begin(intent);
            NativeBridge.recordingStarted();
            main.postDelayed(tick, 1000);
        } catch (IOException | RuntimeException refused) {
            Log.w("Helix", "Vidéo impossible", refused);
            end();
        }
        return START_NOT_STICKY;
    }

    @SuppressWarnings("deprecation")  // Les remplaçants ne lisent pas l'extra partout, ou demandent 33.
    private void begin(Intent intent) throws IOException {
        int sound = showService(intent.getIntExtra(SOUND, SILENT));

        MediaProjectionManager manager =
                (MediaProjectionManager) getSystemService(MEDIA_PROJECTION_SERVICE);
        projection = manager.getMediaProjection(intent.getIntExtra(CODE, 0),
                intent.getParcelableExtra(CONSENT));
        if (projection == null) throw new IOException("Accord refusé");
        projection.registerCallback(projectionEnd, main);

        DisplayMetrics metrics = new DisplayMetrics();
        ((DisplayManager) getSystemService(DISPLAY_SERVICE)).getDisplay(Display.DEFAULT_DISPLAY)
                .getRealMetrics(metrics);
        file = GalleryFile.video(this);
        int[] size = new int[2];
        Surface surface = NativeBridge.startRecorder(file.open().detachFd(), metrics.widthPixels,
                metrics.heightPixels, soundSource(sound), size);
        if (surface == null) throw new IOException("Aucun encodeur vidéo");
        // Si l'écran tourne en route, Android le réduit pour qu'il tienne dans la même image.
        screen = projection.createVirtualDisplay("Helix", size[0], size[1], metrics.densityDpi,
                DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, surface, null, main);
        surface.release();  // L'écran virtuel garde la sienne.
        if (screen == null) throw new IOException("Écran virtuel refusé");
    }

    /**
     * À faire avant tout le reste, sinon Android arrête l'appli. Renvoie le son permis : sans droit
     * au micro en arrière-plan, la vidéo est muette.
     */
    private int showService(int sound) {
        int screenOnly = ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION;
        if (sound == MICROPHONE && Build.VERSION.SDK_INT >= 30) {
            try {
                startForeground(NOTIFICATION, notification(),
                        screenOnly | ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE);
                return sound;
            } catch (RuntimeException refused) {
                Log.w("Helix", "Micro refusé", refused);
                sound = SILENT;
            }
        }
        startForeground(NOTIFICATION, notification(), screenOnly);
        return sound;
    }

    private boolean lowOnSpace() {
        File folder = getExternalFilesDir(null);  // Sur le même stockage que la galerie.
        return folder != null && folder.getUsableSpace() < SPACE_TO_KEEP;
    }

    /** null : vidéo muette, voulue ou parce qu'Android refuse le son. */
    @SuppressLint("MissingPermission")  // Demandée par RecordActivity ; sinon, SecurityException.
    private AudioRecord soundSource(int sound) {
        if (sound == SILENT) return null;
        try {
            boolean apps = sound == APPS;
            int channels = apps ? AudioFormat.CHANNEL_IN_STEREO : AudioFormat.CHANNEL_IN_MONO;
            AudioRecord.Builder builder = new AudioRecord.Builder()
                    .setAudioFormat(new AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(SAMPLE_RATE)
                            .setChannelMask(channels)
                            .build())
                    // Un quart de seconde d'avance, si le téléphone est occupé.
                    .setBufferSizeInBytes(Math.max(SAMPLE_RATE / 4 * (apps ? 4 : 2),
                            AudioRecord.getMinBufferSize(SAMPLE_RATE, channels,
                                    AudioFormat.ENCODING_PCM_16BIT)));
            if (apps) {
                builder.setAudioPlaybackCaptureConfig(
                        new AudioPlaybackCaptureConfiguration.Builder(projection)
                                .addMatchingUsage(AudioAttributes.USAGE_MEDIA)
                                .addMatchingUsage(AudioAttributes.USAGE_GAME)
                                .addMatchingUsage(AudioAttributes.USAGE_UNKNOWN)
                                .build());
            } else {
                builder.setAudioSource(MediaRecorder.AudioSource.MIC);
            }
            return builder.build();
        } catch (RuntimeException refused) {
            Log.w("Helix", "Son refusé", refused);
            return null;
        }
    }

    /** Termine le fichier et tout ce qui a été ouvert, même à moitié. */
    private void end() {
        if (ending) return;
        ending = true;
        main.removeCallbacks(tick);
        // Les dernières images peuvent prendre un instant : jamais sur le thread principal.
        new Thread(() -> {
            boolean saved = NativeBridge.finishRecorder();
            if (file != null) {
                try {
                    if (saved) saved = file.keep();
                    if (!saved) file.discard();
                } catch (RuntimeException lost) {
                    Log.w("Helix", "Vidéo perdue", lost);
                    saved = false;
                }
            }
            boolean kept = saved;
            main.post(() -> release(kept));
        }, "helix-fin-video").start();
    }

    @SuppressWarnings("deprecation")  // stopForeground(int) demande Android 13 pour tous les cas.
    private void release(boolean saved) {
        if (screen != null) screen.release();
        if (projection != null) projection.stop();
        if (instance == this) {
            instance = null;
            NativeBridge.recordingStopped(
                    saved ? NativeBridge.RECORDING_SAVED : NativeBridge.RECORDING_FAILED);
        }
        stopForeground(true);
        stopSelf();
    }

    private Notification notification() {
        NotificationManager manager =
                (NotificationManager) getSystemService(NOTIFICATION_SERVICE);
        manager.createNotificationChannel(new NotificationChannel(CHANNEL,
                getString(R.string.recording), NotificationManager.IMPORTANCE_LOW));
        PendingIntent stop = PendingIntent.getService(this, 0,
                new Intent(this, RecordService.class).setAction(ACTION_STOP),
                PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.ic_recording)
                .setContentTitle(getString(R.string.recording))
                .addAction(new Notification.Action.Builder(null,
                        getString(R.string.stop_recording), stop).build())
                .setOngoing(true)
                .build();
    }
}
