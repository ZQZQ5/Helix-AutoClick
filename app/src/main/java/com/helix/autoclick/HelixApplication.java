package com.helix.autoclick;

import android.app.Application;

/** Démarre le cœur C++ avant l'écran principal comme avant le service. */
public final class HelixApplication extends Application {
    @Override
    public void onCreate() {
        super.onCreate();
        NativeBridge.start(this);
    }
}
