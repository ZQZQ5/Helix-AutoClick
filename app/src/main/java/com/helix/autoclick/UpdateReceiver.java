package com.helix.autoclick;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;

/** Reçoit d'Android l'avancement de l'installation demandée par Updater. */
public final class UpdateReceiver extends BroadcastReceiver {
    @Override
    public void onReceive(Context context, Intent status) {
        NativeBridge.updater().onStatus(status);
    }
}
