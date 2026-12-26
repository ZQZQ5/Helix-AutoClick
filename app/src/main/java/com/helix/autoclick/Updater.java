package com.helix.autoclick;

import android.app.PendingIntent;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageInstaller;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.Log;

import org.json.JSONException;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Met Helix à jour : cherche, télécharge, vérifie, puis laisse Android installer. Savoir si une
 * version est à proposer revient au C++. Réseau et fichiers ont leur thread ; le reste est sur le
 * thread principal.
 */
final class Updater {
    // De quoi laisser finir une installation que l'utilisateur vient d'accepter.
    private static final long ANSWER_DELAY_MS = 10_000;

    private final Context context;
    private final File apk;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ExecutorService background =
            Executors.newSingleThreadExecutor(work -> new Thread(work, "helix-maj"));
    private final Runnable giveUp = () -> stopped(false);

    private String testSource;  // null sauf pendant un essai.
    private boolean homeFocused;

    // Où en est l'installation. Une seule à la fois : le C++ y veille.
    private Runnable whenAllowed;   // Attend l'autorisation d'installer des applis.
    private int session = -1;       // Confiée à Android.
    private Intent confirmation;    // Question d'Android, à poser dès que Helix est devant.
    private boolean confirming;     // Question posée, sans réponse pour l'instant.

    Updater(Context context) {
        this.context = context;
        apk = new File(context.getCacheDir(), "helix.apk");
    }

    /**
     * Remplace GitHub par une autre adresse, pour essayer sans rien publier :
     * am start -n com.helix.autoclick/.MainActivity --es updates http://127.0.0.1:8000/latest.json
     * Sans effet dans une version publiée, qui n'est pas « debuggable ».
     */
    void useTestSource(Intent launch) {
        int debuggable = context.getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE;
        if (debuggable != 0) testSource = launch.getStringExtra("updates");
    }

    /** Répond toujours : releaseFound() ou updateSearchFailed(). */
    void check() {
        String source = testSource;
        background.execute(() -> {
            apk.delete();  // Reste d'un téléchargement interrompu.
            try {
                GitHub.Release latest = GitHub.latest(source);
                if (latest == null) throw new IOException("Rien de publié");
                main.post(() -> NativeBridge.releaseFound(latest.tag, latest.notes, latest.url,
                        latest.size));
            } catch (IOException | JSONException | RuntimeException unavailable) {
                Log.i("Helix", "Aucune mise à jour lisible : " + unavailable);
                main.post(NativeBridge::updateSearchFailed);
            }
        });
    }

    void install(String url, long size) {
        boolean testing = testSource != null;
        Runnable start = () -> background.execute(() -> downloadAndInstall(url, size, testing));
        if (isAllowed()) {
            start.run();
            return;
        }
        whenAllowed = start;
        show(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                Uri.parse("package:" + context.getPackageName())));
    }

    /**
     * L'écran principal gagne ou perd la main. Le focus, et non onResume() : en écran scindé,
     * Helix reste au premier plan pendant que l'utilisateur répond à côté.
     */
    void onHomeFocus(boolean focused) {
        homeFocused = focused;
        if (!focused) return;
        if (whenAllowed != null) {
            Runnable start = whenAllowed;
            whenAllowed = null;
            if (isAllowed()) {
                start.run();
            } else {
                stopped(false);
            }
        } else if (confirmation != null) {
            askConfirmation();
        } else if (confirming) {
            // Android ne dit rien si l'utilisateur a quitté sa question sans y répondre.
            main.removeCallbacks(giveUp);
            main.postDelayed(giveUp, ANSWER_DELAY_MS);
        }
    }

    /** Réponse d'Android à propos d'une session, transmise par UpdateReceiver. */
    @SuppressWarnings("deprecation")  // getParcelableExtra typée : seulement depuis Android 13.
    void onStatus(Intent status) {
        int id = status.getIntExtra(PackageInstaller.EXTRA_SESSION_ID, -1);
        if (session < 0 || id != session) return;  // Un essai précédent.
        int code = status.getIntExtra(PackageInstaller.EXTRA_STATUS,
                PackageInstaller.STATUS_FAILURE);
        if (code == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            confirmation = status.getParcelableExtra(Intent.EXTRA_INTENT);
            if (homeFocused) askConfirmation();
        } else if (code != PackageInstaller.STATUS_SUCCESS) {
            // Un succès ne se voit pas d'ici : Android a déjà remplacé Helix.
            Log.w("Helix", "Installation refusée (" + code + ") : "
                    + status.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE));
            stopped(code != PackageInstaller.STATUS_FAILURE_ABORTED);
        }
    }

    private void askConfirmation() {
        Intent question = confirmation;
        confirmation = null;
        confirming = true;
        show(question);
    }

    private void stopped(boolean failed) {
        main.removeCallbacks(giveUp);
        whenAllowed = null;
        session = -1;
        confirmation = null;
        confirming = false;
        NativeBridge.updateStopped(failed);
    }

    private boolean isAllowed() {
        return Build.VERSION.SDK_INT < 26
                || context.getPackageManager().canRequestPackageInstalls();
    }

    private void show(Intent screen) {
        try {
            context.startActivity(screen.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        } catch (ActivityNotFoundException | SecurityException missing) {
            Log.w("Helix", "Écran d'installation indisponible", missing);
            stopped(true);
        }
    }

    // --- Thread de fond ---

    private void downloadAndInstall(String url, long size, boolean testing) {
        try {
            GitHub.download(url, size, testing, apk,
                    done -> main.post(() -> NativeBridge.updateDownloaded(done)));
            verify();
            handToAndroid();
        } catch (IOException | RuntimeException | PackageManager.NameNotFoundException failed) {
            Log.w("Helix", "Mise à jour abandonnée", failed);
            main.post(() -> stopped(true));
        } finally {
            // Android a sa propre copie : rien à nettoyer une fois Helix remplacé.
            apk.delete();
        }
    }

    /** Android refuserait aussi ces fichiers, mais après avoir dérangé l'utilisateur. */
    @SuppressWarnings("deprecation")  // Les remplaçants ne lisent pas partout un fichier APK.
    private void verify() throws IOException, PackageManager.NameNotFoundException {
        PackageManager packages = context.getPackageManager();
        PackageInfo ours = packages.getPackageInfo(context.getPackageName(),
                PackageManager.GET_SIGNATURES);
        PackageInfo theirs = packages.getPackageArchiveInfo(apk.getPath(),
                PackageManager.GET_SIGNATURES);
        if (theirs == null) throw new IOException("APK illisible");
        if (!ours.packageName.equals(theirs.packageName)) {
            throw new IOException("Autre appli : " + theirs.packageName);
        }
        if (theirs.versionCode <= ours.versionCode) {
            throw new IOException("Version pas plus récente : " + theirs.versionCode);
        }
        // Absente si ce téléphone ne sait pas la lire d'un fichier : Android tranchera.
        if (theirs.signatures != null && !Arrays.equals(ours.signatures, theirs.signatures)) {
            throw new IOException("Signée par quelqu'un d'autre");
        }
    }

    private void handToAndroid() throws IOException {
        PackageInstaller installer = context.getPackageManager().getPackageInstaller();
        for (PackageInstaller.SessionInfo old : installer.getMySessions()) {
            installer.abandonSession(old.getSessionId());
        }
        PackageInstaller.SessionParams params = new PackageInstaller.SessionParams(
                PackageInstaller.SessionParams.MODE_FULL_INSTALL);
        params.setAppPackageName(context.getPackageName());
        params.setSize(apk.length());
        if (Build.VERSION.SDK_INT >= 31) {
            params.setRequireUserAction(
                    PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED);
        }
        int id = installer.createSession(params);
        try (PackageInstaller.Session open = installer.openSession(id)) {
            try (InputStream in = new FileInputStream(apk);
                    OutputStream out = open.openWrite(apk.getName(), 0, apk.length())) {
                byte[] buffer = new byte[64 << 10];
                for (int read = in.read(buffer); read >= 0; read = in.read(buffer)) {
                    out.write(buffer, 0, read);
                }
                open.fsync(out);
            }
            main.post(() -> {
                session = id;
                NativeBridge.updateInstalling();
            });
            // Modifiable, car Android y ajoute son résultat ; explicite, donc à nous seuls.
            int flags = PendingIntent.FLAG_UPDATE_CURRENT
                    | (Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0);
            open.commit(PendingIntent.getBroadcast(context, id,
                    new Intent(context, UpdateReceiver.class), flags).getIntentSender());
        }
    }
}
