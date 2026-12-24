package com.helix.autoclick;

import android.os.SystemClock;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.function.LongConsumer;

/**
 * Lit les versions publiées sur GitHub. Bloque le temps du réseau : jamais sur le thread principal.
 * Les requêtes ne contiennent rien sur l'utilisateur ni sur ses réglages.
 */
final class GitHub {
    private static final String LATEST =
            "https://api.github.com/repos/ZQZQ5/Helix-AutoClick/releases/latest";
    private static final List<String> API_HOSTS = Collections.singletonList("api.github.com");
    // github.com redirige vers le second, qui sert les fichiers. Aucun autre n'est accepté.
    private static final List<String> FILE_HOSTS =
            Arrays.asList("github.com", "release-assets.githubusercontent.com");

    private static final int MAX_REDIRECTS = 5;
    private static final int CONNECT_TIMEOUT_MS = 5_000;
    private static final int READ_TIMEOUT_MS = 10_000;
    private static final long MAX_ANSWER = 1L << 20;
    private static final long MAX_APK = 200L << 20;
    private static final long PROGRESS_INTERVAL_MS = 100;

    static final class Release {
        final String tag;
        final String notes;
        final String url;
        final long size;

        Release(String tag, String notes, String url, long size) {
            this.tag = tag;
            this.notes = notes;
            this.url = url;
            this.size = size;
        }
    }

    private GitHub() {}

    /**
     * La dernière version publiée, ou null si elle ne contient pas d'APK.
     *
     * @param testSource adresse de remplacement, ou null (voir Updater.useTestSource).
     */
    static Release latest(String testSource) throws IOException, JSONException {
        ByteArrayOutputStream answer = new ByteArrayOutputStream();
        fetch(testSource != null ? testSource : LATEST, testSource != null ? null : API_HOSTS,
                MAX_ANSWER, answer, done -> {});
        JSONObject release = new JSONObject(
                new String(answer.toByteArray(), StandardCharsets.UTF_8));
        JSONArray files = release.getJSONArray("assets");
        for (int i = 0; i < files.length(); i++) {
            JSONObject file = files.getJSONObject(i);
            if (!file.getString("name").toLowerCase(Locale.ROOT).endsWith(".apk")) continue;
            return new Release(release.getString("tag_name"),
                    release.isNull("body") ? "" : release.getString("body"),
                    file.getString("browser_download_url"), file.getLong("size"));
        }
        return null;
    }

    /** @param size taille annoncée, en octets ; un fichier d'une autre taille est refusé. */
    static void download(String url, long size, boolean testing, File into, LongConsumer progress)
            throws IOException {
        long received;
        try (OutputStream out = new FileOutputStream(into)) {
            received = fetch(url, testing ? null : FILE_HOSTS, size > 0 ? size : MAX_APK, out,
                    progress);
        }
        if (size > 0 && received != size) {
            throw new IOException("Fichier incomplet : " + received + " octets sur " + size);
        }
    }

    /** @param hosts serveurs acceptés, en HTTPS ; null pour un essai, sans restriction. */
    private static long fetch(String address, List<String> hosts, long limit, OutputStream out,
            LongConsumer progress) throws IOException {
        HttpURLConnection connection = open(address, hosts);
        try (InputStream in = connection.getInputStream()) {
            byte[] buffer = new byte[64 << 10];
            long received = 0;
            long reportedAt = 0;
            for (int read = in.read(buffer); read >= 0; read = in.read(buffer)) {
                received += read;
                if (received > limit) throw new IOException("Réponse trop longue");
                out.write(buffer, 0, read);
                long now = SystemClock.uptimeMillis();
                if (now - reportedAt >= PROGRESS_INTERVAL_MS) {
                    reportedAt = now;
                    progress.accept(received);
                }
            }
            return received;
        } finally {
            connection.disconnect();
        }
    }

    /** Suit les redirections une à une, pour vérifier chaque adresse avant de s'y connecter. */
    private static HttpURLConnection open(String address, List<String> hosts) throws IOException {
        URL url = new URL(address);
        for (int hop = 0; hop <= MAX_REDIRECTS; hop++) {
            String host = url.getHost().toLowerCase(Locale.ROOT);
            if (hosts != null && !(url.getProtocol().equals("https") && hosts.contains(host))) {
                throw new IOException("Adresse refusée : " + url.getProtocol() + "://" + host);
            }
            HttpURLConnection connection = (HttpURLConnection) url.openConnection();
            connection.setInstanceFollowRedirects(false);
            connection.setConnectTimeout(CONNECT_TIMEOUT_MS);
            connection.setReadTimeout(READ_TIMEOUT_MS);
            connection.setRequestProperty("User-Agent", "Helix-AutoClick");
            int status = connection.getResponseCode();
            if (status == HttpURLConnection.HTTP_OK) return connection;
            String next = connection.getHeaderField("Location");
            connection.disconnect();
            if (status / 100 != 3 || next == null) throw new IOException("Réponse HTTP " + status);
            url = new URL(url, next);
        }
        throw new IOException("Trop de redirections");
    }
}
