package com.helix.autoclick;

import android.Manifest;
import android.annotation.TargetApi;
import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.media.projection.MediaProjectionConfig;
import android.media.projection.MediaProjectionManager;
import android.os.Build;
import android.os.Bundle;
import android.widget.Toast;

/**
 * Écran transparent, le temps qu'Android demande à l'utilisateur s'il accepte de filmer son écran.
 * Seule une activité peut le demander, et l'accord ne vaut que pour une vidéo.
 */
@TargetApi(29)
public final class RecordActivity extends Activity {
    private static final String SOUND = "sound";
    private static final int ASK_SOUND = 1;
    private static final int ASK_SCREEN = 2;

    private static boolean asking;

    private int sound;
    private boolean answered;

    /** @param sound une des constantes de RecordService. */
    static void open(Context context, int sound) {
        context.startActivity(new Intent(context, RecordActivity.class)
                .putExtra(SOUND, sound)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_NO_ANIMATION));
    }

    /** Une demande est à l'écran. Thread principal. */
    static boolean isAsking() {
        return asking;
    }

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        if (saved != null) {  // Processus relancé entre-temps : plus personne n'attend la réponse.
            finish();
            return;
        }
        asking = true;
        sound = getIntent().getIntExtra(SOUND, RecordService.SILENT);
        if (sound != RecordService.SILENT && checkSelfPermission(Manifest.permission.RECORD_AUDIO)
                != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[] {Manifest.permission.RECORD_AUDIO}, ASK_SOUND);
        } else {
            askScreen();
        }
    }

    @Override
    public void onRequestPermissionsResult(int request, String[] names, int[] results) {
        if (request != ASK_SOUND) return;
        if (results.length == 0 || results[0] != PackageManager.PERMISSION_GRANTED) {
            // Android ne repose plus la question après deux refus : une vidéo muette vaut mieux
            // qu'un bouton qui ne fait rien.
            sound = RecordService.SILENT;
            Toast.makeText(this, R.string.record_without_sound, Toast.LENGTH_LONG).show();
        }
        askScreen();
    }

    private void askScreen() {
        MediaProjectionManager manager =
                (MediaProjectionManager) getSystemService(MEDIA_PROJECTION_SERVICE);
        // L'écran entier : filmer une seule appli laisserait dehors le panneau et les curseurs.
        startActivityForResult(Build.VERSION.SDK_INT >= 34
                ? manager.createScreenCaptureIntent(
                        MediaProjectionConfig.createConfigForDefaultDisplay())
                : manager.createScreenCaptureIntent(), ASK_SCREEN);
    }

    @Override
    protected void onActivityResult(int request, int code, Intent consent) {
        if (request != ASK_SCREEN || answered) return;
        if (code == RESULT_OK && consent != null) {
            answered = true;
            RecordService.start(this, code, consent, sound);
        }
        finish();
    }

    @Override
    protected void onStop() {
        super.onStop();
        // Parti ailleurs sans répondre : Helix ne doit pas attendre indéfiniment.
        if (!isFinishing()) finishAndRemoveTask();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        asking = false;
        if (!answered) NativeBridge.recordingStopped(NativeBridge.RECORDING_CANCELLED);
    }
}
