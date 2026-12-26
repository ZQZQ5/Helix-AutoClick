package com.helix.autoclick;

import android.app.Activity;
import android.content.ContentUris;
import android.database.Cursor;
import android.media.Image;
import android.media.MediaCodec;
import android.media.MediaExtractor;
import android.media.MediaFormat;
import android.net.Uri;
import android.os.Bundle;
import android.provider.MediaStore;
import android.util.Log;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Locale;

/**
 * Relit la dernière vidéo de Helix et dit ce qu'elle contient : absente des versions publiées. Avec le
 * métronome de TargetActivity, chaque flash doit tomber en même temps que son bip.
 *
 * adb shell am start -n com.helix.autoclick/.VideoCheckActivity ; adb logcat -s HelixVideo
 */
public final class VideoCheckActivity extends Activity {
    private static final String TAG = "HelixVideo";

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        new Thread(() -> {
            try {
                check();
            } catch (Exception failed) {
                Log.e(TAG, "illisible", failed);
            }
            Log.i(TAG, "fin");
            runOnUiThread(this::finish);
        }).start();
    }

    private void check() throws IOException {
        Uri videos = MediaStore.Video.Media.EXTERNAL_CONTENT_URI;
        String[] fields = {MediaStore.Video.Media._ID, MediaStore.Video.Media.DISPLAY_NAME,
                MediaStore.Video.Media.SIZE, MediaStore.Video.Media.RELATIVE_PATH};
        long id;
        try (Cursor found = getContentResolver().query(videos, fields, null, null,
                MediaStore.Video.Media._ID + " DESC")) {
            if (found == null || !found.moveToFirst()) {
                Log.i(TAG, "aucune video");
                return;
            }
            id = found.getLong(0);
            Log.i(TAG, "fichier " + found.getString(3) + found.getString(1) + " "
                    + found.getLong(2) / 1024 + " Ko");
        }
        Uri video = ContentUris.withAppendedId(videos, id);
        MediaExtractor extractor = new MediaExtractor();
        extractor.setDataSource(this, video, null);
        int tracks = extractor.getTrackCount();
        extractor.release();
        for (int i = 0; i < tracks; i++) checkTrack(video, i);
    }

    private void checkTrack(Uri video, int index) throws IOException {
        MediaExtractor extractor = new MediaExtractor();
        extractor.setDataSource(this, video, null);
        MediaFormat format = extractor.getTrackFormat(index);
        String type = format.getString(MediaFormat.KEY_MIME);
        extractor.selectTrack(index);
        Log.i(TAG, "piste " + type + " duree="
                + format.getLong(MediaFormat.KEY_DURATION) / 1000 + " ms");
        boolean pictures = type.startsWith("video/");
        if (pictures) {
            Log.i(TAG, "image " + format.getInteger(MediaFormat.KEY_WIDTH) + "x"
                    + format.getInteger(MediaFormat.KEY_HEIGHT));
        }
        MediaCodec decoder = MediaCodec.createDecoderByType(type);
        decoder.configure(format, null, null, 0);
        decoder.start();
        MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
        boolean sent = false;
        boolean bright = false;
        int count = 0;
        long last = -1;
        long widest = 0;
        Tone tone = new Tone();
        int channels = 1;
        int rate = 48_000;
        StringBuilder marks = new StringBuilder();
        StringBuilder gaps = new StringBuilder();
        while (true) {
            if (!sent) {
                int in = decoder.dequeueInputBuffer(5_000);
                if (in >= 0) {
                    int size = extractor.readSampleData(decoder.getInputBuffer(in), 0);
                    sent = size < 0;
                    decoder.queueInputBuffer(in, 0, Math.max(size, 0),
                            Math.max(extractor.getSampleTime(), 0),
                            sent ? MediaCodec.BUFFER_FLAG_END_OF_STREAM : 0);
                    if (!sent) extractor.advance();
                }
            }
            int out = decoder.dequeueOutputBuffer(info, 5_000);
            if (out == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED && !pictures) {
                channels = decoder.getOutputFormat().getInteger(MediaFormat.KEY_CHANNEL_COUNT);
                rate = decoder.getOutputFormat().getInteger(MediaFormat.KEY_SAMPLE_RATE);
            }
            if (out < 0) continue;
            long at = info.presentationTimeUs;
            if (info.size > 0) {
                count++;
                if (last >= 0) {
                    widest = Math.max(widest, at - last);
                    if (at - last > 200_000) {
                        gaps.append(ms(last)).append("->").append(ms(at)).append(' ');
                    }
                }
                last = at;
                if (pictures) {
                    boolean now = light(decoder.getOutputImage(out)) > 150;
                    if (now && !bright) marks.append(ms(at)).append(' ');
                    bright = now;
                } else {
                    ByteBuffer sound = decoder.getOutputBuffer(out);
                    sound.position(info.offset);
                    sound.limit(info.offset + info.size);
                    java.nio.ShortBuffer samples =
                            sound.order(ByteOrder.LITTLE_ENDIAN).asShortBuffer();
                    for (int i = 0; i * channels < samples.limit(); i++) {
                        tone.add(samples.get(i * channels), at + i * 1_000_000L / rate, rate);
                    }
                }
            }
            decoder.releaseOutputBuffer(out, false);
            if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) break;
        }
        decoder.stop();
        decoder.release();
        extractor.release();
        Log.i(TAG, (pictures ? "images=" : "trames=") + count + " derniere=" + ms(last)
                + " plus grand ecart=" + ms(widest) + " trous: " + gaps);
        Log.i(TAG, pictures ? "flashs: " + marks : "bips: " + tone.starts());
    }

    /** Suit la seule note du métronome, 1 kHz, par tranches de 5 ms : le reste du son est ignoré. */
    private static final class Tone {
        private static final int SLICE = 240;

        private final java.util.List<long[]> slices = new java.util.ArrayList<>();
        private double sine;
        private double cosine;
        private int count;
        private long start;

        void add(short sample, long at, int rate) {
            if (count == 0) start = at;
            double angle = 2 * Math.PI * 1000 * count / rate;
            sine += sample * Math.sin(angle);
            cosine += sample * Math.cos(angle);
            if (++count < SLICE) return;
            slices.add(new long[] {start, (long) (Math.hypot(sine, cosine) * 2 / SLICE)});
            sine = cosine = 0;
            count = 0;
        }

        String starts() {
            long loudest = 0;
            for (long[] slice : slices) loudest = Math.max(loudest, slice[1]);
            StringBuilder found = new StringBuilder();
            long last = -1_000_000;
            for (long[] slice : slices) {
                if (slice[1] < loudest * 0.4) continue;
                if (slice[0] - last > 300_000) found.append(ms(slice[0])).append(' ');
                last = slice[0];
            }
            return found + "(force " + loudest + ")";
        }
    }

    /** Clarté moyenne de la moitié haute, sur quelques points. */
    private static int light(Image image) {
        Image.Plane luma = image.getPlanes()[0];
        ByteBuffer bytes = luma.getBuffer();
        int total = 0;
        for (int i = 1; i <= 10; i++) {
            int x = image.getWidth() * i / 12;
            int y = image.getHeight() * (3 + i) / 24;
            total += bytes.get(y * luma.getRowStride() + x * luma.getPixelStride()) & 0xFF;
        }
        image.close();
        return total / 10;
    }

    private static String ms(long microseconds) {
        return String.format(Locale.ROOT, "%d", microseconds / 1000);
    }
}
