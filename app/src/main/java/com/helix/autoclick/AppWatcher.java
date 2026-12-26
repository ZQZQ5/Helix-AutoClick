package com.helix.autoclick;

import android.accessibilityservice.AccessibilityService;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ResolveInfo;
import android.os.Build;
import android.os.Handler;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityNodeInfo;

/**
 * Dit au C++ quelle appli est affichée, pour charger sa config. Seul le nom de l'appli est lu,
 * jamais ce qu'elle montre.
 */
final class AppWatcher {
    private final AccessibilityService service;
    private final Handler main;
    private final PackageManager packages;

    AppWatcher(AccessibilityService service, Handler main) {
        this.service = service;
        this.main = main;
        packages = service.getPackageManager();
    }

    /** Une fenêtre vient de s'ouvrir. Thread principal. */
    void onWindowOpened(AccessibilityEvent event) {
        CharSequence name = event.getPackageName();
        CharSequence screen = event.getClassName();
        if (name == null || screen == null || isRecordingRequest(name, screen)) return;
        // Clavier, volet des notifications, volume, bulle : l'appli dessous n'a pas changé.
        if (!isScreen(name.toString(), screen.toString())) return;
        report(name.toString());
    }

    /** Demande quelle appli est devant, sans attendre qu'elle ouvre une fenêtre. */
    void ask() {
        // L'appli interrogée peut être bloquée : jamais sur le thread principal.
        new Thread(() -> {
            AccessibilityNodeInfo root = service.getRootInActiveWindow();
            CharSequence name = root != null ? root.getPackageName() : null;
            if (name == null) return;
            String found = name.toString();
            main.post(() -> {
                if (isOurs(found) || isHome(found)
                        || packages.getLaunchIntentForPackage(found) != null) {
                    report(found);
                }
            });
        }, "helix-appli").start();
    }

    private void report(String name) {
        // L'accueil du téléphone et Helix n'ont pas de config à eux : c'est la générale.
        if (isOurs(name) || isHome(name)) {
            NativeBridge.appInFront("", "");
            return;
        }
        String label;
        try {
            label = packages.getApplicationInfo(name, 0).loadLabel(packages).toString();
        } catch (PackageManager.NameNotFoundException hidden) {
            label = name;
        }
        NativeBridge.appInFront(name, label);
    }

    /** Demander à filmer une appli ne la fait pas quitter. */
    private boolean isRecordingRequest(CharSequence name, CharSequence screen) {
        if (RecordActivity.class.getName().contentEquals(screen)) return true;
        // Les questions d'Android viennent d'applis à lui, sans icône dans l'accueil.
        return Build.VERSION.SDK_INT >= 29 && RecordActivity.isAsking()
                && packages.getLaunchIntentForPackage(name.toString()) == null
                && !isHome(name.toString());
    }

    private boolean isScreen(String name, String screen) {
        try {
            packages.getActivityInfo(new ComponentName(name, screen), 0);
            return true;
        } catch (PackageManager.NameNotFoundException notAnActivity) {
            return false;
        }
    }

    private boolean isOurs(String name) {
        return name.equals(((Context) service).getPackageName());
    }

    private boolean isHome(String name) {
        ResolveInfo home = packages.resolveActivity(
                new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME),
                PackageManager.MATCH_DEFAULT_ONLY);
        return home != null && name.equals(home.activityInfo.packageName);
    }
}
