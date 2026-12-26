#include "android/screen_recorder.h"

#include <android/log.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace helix {
namespace {

using namespace std::chrono_literals;

constexpr char kVideoType[] = "video/avc";
constexpr char kSoundType[] = "audio/mp4a-latm";
constexpr auto kPatience = 3s;  // Pour les dernières images, à l'arrêt.

// Valeurs de MediaCodecInfo et MediaFormat, absentes des en-têtes du NDK.
constexpr int kColorFormatSurface = 0x7F000789;
constexpr int kColorBt709 = 1;
constexpr int kColorLimitedRange = 2;
constexpr int kColorTransferSdr = 3;
constexpr int kAacLowComplexity = 2;

struct DeleteFormat {
    void operator()(AMediaFormat* format) const { AMediaFormat_delete(format); }
};
using Format = std::unique_ptr<AMediaFormat, DeleteFormat>;

// La même horloge que celle des images de l'écran : CLOCK_MONOTONIC.
std::int64_t nowUs() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(now).count();
}

}  // namespace

std::unique_ptr<ScreenRecorder> ScreenRecorder::start(int fd, Size screen,
                                                      const Recording& options,
                                                      std::unique_ptr<SoundSource> sound) {
    std::unique_ptr<ScreenRecorder> recorder(new ScreenRecorder(fd));
    const std::vector<VideoFormat> formats = videoFormats(screen, options);
    if (std::none_of(formats.begin(), formats.end(),
                     [&](const VideoFormat& format) { return recorder->openVideo(format); })) {
        return nullptr;
    }
    const bool audible = sound && recorder->openSound(std::move(sound));
    recorder->file_ = std::make_unique<Mp4File>(fd, audible ? 2 : 1, nowUs());
    recorder->videoThread_ = std::thread([self = recorder.get()] { self->runVideo(); });
    if (audible) recorder->soundThread_ = std::thread([self = recorder.get()] { self->runSound(); });
    return recorder;
}

ScreenRecorder::~ScreenRecorder() {
    finish();
    file_.reset();
    video_.reset();
    sound_.reset();
    if (surface_) ANativeWindow_release(surface_);
    close(fd_);
}

bool ScreenRecorder::openVideo(const VideoFormat& format) {
    if (__builtin_available(android 26, *)) {
        const Format wanted(AMediaFormat_new());
        AMediaFormat* f = wanted.get();
        AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, kVideoType);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_WIDTH, format.width);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_HEIGHT, format.height);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, kColorFormatSurface);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, format.bitrate);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_FRAME_RATE, format.fps);
        AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);  // Secondes.
        // Un écran à 120 Hz enverrait sinon deux fois trop d'images.
        AMediaFormat_setFloat(f, "max-fps-to-encoder", static_cast<float>(format.fps));
        // Android n'envoie rien tant que l'écran ne change pas.
        AMediaFormat_setInt64(f, "repeat-previous-frame-after", 100'000);
        AMediaFormat_setInt32(f, "color-standard", kColorBt709);
        AMediaFormat_setInt32(f, "color-range", kColorLimitedRange);
        AMediaFormat_setInt32(f, "color-transfer", kColorTransferSdr);

        Codec codec(AMediaCodec_createEncoderByType(kVideoType));
        if (!codec) return false;
        ANativeWindow* surface = nullptr;
        if (AMediaCodec_configure(codec.get(), f, nullptr, nullptr,
                                  AMEDIACODEC_CONFIGURE_FLAG_ENCODE) != AMEDIA_OK ||
            AMediaCodec_createInputSurface(codec.get(), &surface) != AMEDIA_OK) {
            return false;
        }
        if (AMediaCodec_start(codec.get()) != AMEDIA_OK) {
            ANativeWindow_release(surface);
            return false;
        }
        __android_log_print(ANDROID_LOG_INFO, "Helix", "Vidéo %dx%d, %d images/s, %d kbit/s",
                            format.width, format.height, format.fps, format.bitrate / 1000);
        format_ = format;
        video_ = std::move(codec);
        surface_ = surface;
        return true;
    }
    return false;
}

bool ScreenRecorder::openSound(std::unique_ptr<SoundSource> source) {
    const Format wanted(AMediaFormat_new());
    AMediaFormat* f = wanted.get();
    AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, kSoundType);
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, source->rate());
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, source->channels());
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, 96'000 * source->channels());
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_AAC_PROFILE, kAacLowComplexity);
    Codec codec(AMediaCodec_createEncoderByType(kSoundType));
    if (!codec ||
        AMediaCodec_configure(codec.get(), f, nullptr, nullptr,
                              AMEDIACODEC_CONFIGURE_FLAG_ENCODE) != AMEDIA_OK ||
        AMediaCodec_start(codec.get()) != AMEDIA_OK || !source->start()) {
        __android_log_print(ANDROID_LOG_WARN, "Helix", "Vidéo sans son : la source ne démarre pas");
        return false;
    }
    sound_ = std::move(codec);
    source_ = std::move(source);
    return true;
}

void ScreenRecorder::pause(bool on) {
    {
        const std::lock_guard lock(pausesMutex_);
        if (on) {
            pauses_.begin(nowUs());
        } else {
            pauses_.end(nowUs());
        }
    }
    suspendVideo(on);
}

void ScreenRecorder::suspendVideo(bool on) {
    if (__builtin_available(android 26, *)) {
        const Format change(AMediaFormat_new());
        AMediaFormat_setInt32(change.get(), "drop-input-frames", on ? 1 : 0);
        // Au retour, une image complète : la première gardée ne peut pas dépendre d'une autre.
        if (!on) AMediaFormat_setInt32(change.get(), "request-sync", 0);
        AMediaCodec_setParameters(video_.get(), change.get());
    }
}

bool ScreenRecorder::place(AMediaCodecBufferInfo& info, bool video) {
    std::optional<std::int64_t> at;
    {
        const std::lock_guard lock(pausesMutex_);
        at = pauses_.place(info.presentationTimeUs);
        if (!at && video) at = pauses_.squeeze(info.presentationTimeUs);
    }
    if (!at) {
        // Une image retirée manque à celles qui la suivent, jusqu'à la prochaine complète.
        if (video) needsKeyFrame_ = true;
        return false;
    }
    constexpr std::uint32_t kKeyFrame = 1;  // MediaCodec.BUFFER_FLAG_KEY_FRAME
    if (video && needsKeyFrame_) {
        if ((info.flags & kKeyFrame) == 0) return false;
        needsKeyFrame_ = false;
    }
    info.presentationTimeUs = *at;
    return true;
}

bool ScreenRecorder::finish() {
    if (!file_ || stopping_.exchange(true)) return false;
    suspendVideo(false);  // Arrêtée en pause, l'encodeur doit encore dire sa fin.
    if (__builtin_available(android 26, *)) AMediaCodec_signalEndOfInputStream(video_.get());
    if (source_) source_->stop();
    videoThread_.join();
    if (soundThread_.joinable()) soundThread_.join();
    return file_->close() && filmed_;
}

ScreenRecorder::Pulled ScreenRecorder::pull(AMediaCodec* codec, int& track, std::int64_t waitUs) {
    AMediaCodecBufferInfo info{};
    const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec, &info, waitUs);
    if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) return Pulled::Nothing;
    if (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) return Pulled::Something;
    if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        const Format format(AMediaCodec_getOutputFormat(codec));
        if (track < 0) track = file_->addTrack(format.get());
        return Pulled::Something;
    }
    if (index < 0) return Pulled::End;  // L'encodeur a lâché.
    std::size_t capacity = 0;
    const std::uint8_t* data =
        AMediaCodec_getOutputBuffer(codec, static_cast<std::size_t>(index), &capacity);
    // Les réglages de l'encodeur sont déjà dans le format de la piste.
    const bool sample = info.size > 0 && (info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG) == 0;
    const bool video = codec == video_.get();
    if (data && sample && place(info, video)) {
        file_->write(track, data, info);
        if (video) filmed_ = true;
    }
    AMediaCodec_releaseOutputBuffer(codec, static_cast<std::size_t>(index), false);
    return (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) ? Pulled::End : Pulled::Something;
}

void ScreenRecorder::drain(AMediaCodec* codec, int& track) {
    const auto limit = std::chrono::steady_clock::now() + kPatience;
    while (pull(codec, track, 20'000) != Pulled::End && std::chrono::steady_clock::now() < limit) {
    }
    if (track < 0) file_->giveUpTrack();
}

void ScreenRecorder::runVideo() {
    int track = -1;
    while (!stopping_) {
        if (pull(video_.get(), track, 50'000) == Pulled::End) {
            videoEnded_ = true;
            break;
        }
    }
    drain(video_.get(), track);
}

void ScreenRecorder::runSound() {
    int track = -1;
    const std::int64_t frameBytes = source_->channels() * 2;
    const auto lasts = [&](std::int64_t frames) { return frames * 1'000'000 / source_->rate(); };
    // Ce qui attendait déjà dans les tampons a été entendu plus tôt qu'il n'est lu : les premiers
    // morceaux ne servent qu'à trouver l'heure juste, celle qui place le son au plus tôt.
    constexpr int kWarmUp = 12;  // Un quart de seconde.
    std::int64_t firstUs = 0;    // L'heure du son numéro 0.
    std::int64_t frames = 0;     // Lus depuis le début.
    for (int reads = 0; !stopping_; ++reads) {
        const int bytes = source_->read();
        if (bytes <= 0) break;
        const std::int64_t count = bytes / frameBytes;
        const std::int64_t heardUs =
            source_->heardAt(frames).value_or(nowUs() - lasts(count)) - lasts(frames);
        if (reads == 0) firstUs = heardUs;
        if (reads < kWarmUp) {
            firstUs = std::min(firstUs, heardUs);
        } else {
            // Ensuite le temps se compte en sons lus, plus régulier que l'horloge ; s'il en manque,
            // il s'y recale.
            if (heardUs - firstUs > 200'000) firstUs = heardUs;
            feedSound(bytes, firstUs + lasts(frames), track);
        }
        frames += count;
    }
    // Un tampon vide marqué « fin ».
    for (int tries = 0; tries < 50; ++tries) {
        const ssize_t index = AMediaCodec_dequeueInputBuffer(sound_.get(), 10'000);
        if (index >= 0) {
            AMediaCodec_queueInputBuffer(sound_.get(), static_cast<std::size_t>(index), 0, 0,
                                         static_cast<std::uint64_t>(firstUs + lasts(frames)),
                                         AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
            break;
        }
        pull(sound_.get(), track, 0);
    }
    drain(sound_.get(), track);
}

void ScreenRecorder::feedSound(int bytes, std::int64_t timeUs, int& track) {
    const std::int64_t bytesPerSecond = std::int64_t{source_->rate()} * source_->channels() * 2;
    int done = 0;
    for (int tries = 0; done < bytes && tries < 50; ++tries) {
        while (pull(sound_.get(), track, 0) == Pulled::Something) {
        }
        const ssize_t index = AMediaCodec_dequeueInputBuffer(sound_.get(), 5'000);
        if (index < 0) continue;
        std::size_t capacity = 0;
        std::uint8_t* input =
            AMediaCodec_getInputBuffer(sound_.get(), static_cast<std::size_t>(index), &capacity);
        const int part = input ? std::min(bytes - done, static_cast<int>(capacity)) : 0;
        if (part > 0) std::memcpy(input, source_->data() + done, static_cast<std::size_t>(part));
        AMediaCodec_queueInputBuffer(
            sound_.get(), static_cast<std::size_t>(index), 0, static_cast<std::size_t>(part),
            static_cast<std::uint64_t>(timeUs + std::int64_t{done} * 1'000'000 / bytesPerSecond), 0);
        done += part;
    }
}

}  // namespace helix
