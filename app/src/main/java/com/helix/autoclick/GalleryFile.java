package com.helix.autoclick;

import android.annotation.TargetApi;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.net.Uri;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.provider.MediaStore;
import android.util.Log;

import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * Une image ou une vidéo dans l'album Helix de la galerie. Invisible des autres applis jusqu'à
 * keep(). Depuis Android 10, ajouter ses propres fichiers ne demande aucune autorisation.
 */
@TargetApi(29)
final class GalleryFile {
    private final ContentResolver resolver;
    private final Uri uri;

    private GalleryFile(ContentResolver resolver, Uri uri) {
        this.resolver = resolver;
        this.uri = uri;
    }

    static GalleryFile image(Context context, boolean lossless) throws IOException {
        return create(context,
                MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY),
                Environment.DIRECTORY_PICTURES, lossless ? "image/png" : "image/jpeg",
                lossless ? ".png" : ".jpg");
    }

    static GalleryFile video(Context context) throws IOException {
        return create(context,
                MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY),
                Environment.DIRECTORY_MOVIES, "video/mp4", ".mp4");
    }

    private static GalleryFile create(Context context, Uri collection, String folder, String type,
            String extension) throws IOException {
        String date = new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.ROOT).format(new Date());
        ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.DISPLAY_NAME, "Helix_" + date + extension);
        values.put(MediaStore.MediaColumns.MIME_TYPE, type);
        values.put(MediaStore.MediaColumns.RELATIVE_PATH, folder + "/Helix");
        values.put(MediaStore.MediaColumns.IS_PENDING, 1);
        ContentResolver resolver = context.getContentResolver();
        Uri uri = resolver.insert(collection, values);
        if (uri == null) throw new IOException("La galerie refuse un nouveau fichier");
        return new GalleryFile(resolver, uri);
    }

    ParcelFileDescriptor open() throws IOException {
        ParcelFileDescriptor file = resolver.openFileDescriptor(uri, "rw");
        if (file == null) throw new IOException("Fichier de la galerie introuvable");
        return file;
    }

    /** Renvoie false si la galerie ne l'a pas gardé. */
    boolean keep() {
        ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.IS_PENDING, 0);
        return resolver.update(uri, values, null, null) == 1;
    }

    void discard() {
        try {
            resolver.delete(uri, null, null);
        } catch (RuntimeException refused) {
            // Il reste invisible, et Android l'efface de lui-même au bout de quelques jours.
            Log.w("Helix", "Fichier non effacé", refused);
        }
    }
}
