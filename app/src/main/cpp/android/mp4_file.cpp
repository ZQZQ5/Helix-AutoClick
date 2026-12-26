#include "android/mp4_file.h"

#include <android/api-level.h>

#include <algorithm>

namespace helix {
namespace {

// Android 10 arrête d'écrire à 4 Gio, sans le dire. Les suivants n'ont plus cette limite.
constexpr std::int64_t kAndroid10Limit = 3'900'000'000;
// Une piste qui n'est pas arrivée à ce moment-là ne viendra plus : l'image, elle, s'accumule.
constexpr std::int64_t kTrackPatienceUs = 3'000'000;

}  // namespace

Mp4File::Mp4File(int fd, int tracks, std::int64_t startUs)
    : muxer_(AMediaMuxer_new(fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4)), expected_(tracks),
      startUs_(startUs), failed_(muxer_ == nullptr) {}

int Mp4File::addTrack(const AMediaFormat* format) {
    const std::lock_guard lock(mutex_);
    if (failed_ || started_) return -1;
    const auto track = static_cast<int>(AMediaMuxer_addTrack(muxer_.get(), format));
    if (track < 0) {
        failed_ = true;
        return -1;
    }
    lastUs_.resize(static_cast<std::size_t>(track) + 1, -1);
    startIfReady();
    return track;
}

void Mp4File::giveUpTrack() {
    const std::lock_guard lock(mutex_);
    --expected_;
    startIfReady();
}

void Mp4File::startIfReady() {
    if (failed_ || started_ || lastUs_.empty()) return;
    if (static_cast<int>(lastUs_.size()) < expected_) return;
    started_ = true;
    failed_ = AMediaMuxer_start(muxer_.get()) != AMEDIA_OK;
    for (const Sample& sample : waiting_) put(sample.track, sample.bytes.data(), sample.info);
    waiting_ = {};
}

void Mp4File::write(int track, const std::uint8_t* data, const AMediaCodecBufferInfo& info) {
    const std::lock_guard lock(mutex_);
    if (failed_ || track < 0) return;
    if (!started_ && info.presentationTimeUs - startUs_ > kTrackPatienceUs) {
        expected_ = static_cast<int>(lastUs_.size());
        startIfReady();
    }
    if (started_) {
        put(track, data, info);
        return;
    }
    Sample& sample = waiting_.emplace_back(Sample{track, info, {}});
    sample.bytes.assign(data + info.offset, data + info.offset + info.size);
    sample.info.offset = 0;
}

void Mp4File::put(int track, const std::uint8_t* data, AMediaCodecBufferInfo info) {
    if (failed_) return;
    std::int64_t& last = lastUs_[static_cast<std::size_t>(track)];
    // Le temps avance toujours dans une piste : une image d'avant le début se range au début.
    info.presentationTimeUs = std::max(info.presentationTimeUs - startUs_, last + 1);
    last = info.presentationTimeUs;
    if (AMediaMuxer_writeSampleData(muxer_.get(), static_cast<std::size_t>(track), data, &info) !=
        AMEDIA_OK) {
        failed_ = true;  // Plus de place, le plus souvent.
    }
    bytes_ += info.size;
}

bool Mp4File::writable() {
    const std::lock_guard lock(mutex_);
    static const bool limited = android_get_device_api_level() < 30;
    return !failed_ && !(limited && bytes_ > kAndroid10Limit);
}

bool Mp4File::close() {
    const std::lock_guard lock(mutex_);
    const bool filled = started_ && std::any_of(lastUs_.begin(), lastUs_.end(),
                                                [](std::int64_t last) { return last >= 0; });
    // Après une erreur d'écriture, Android refuse souvent de terminer : le fichier est alors perdu.
    // D'où writable(), à surveiller pour s'arrêter avant.
    const bool closed = started_ && AMediaMuxer_stop(muxer_.get()) == AMEDIA_OK;
    muxer_.reset();
    return filled && closed;
}

}  // namespace helix
