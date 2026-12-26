#pragma once

#include <media/NdkMediaMuxer.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace helix {

// Un fichier MP4 rempli par plusieurs encodeurs à la fois. Tout thread.
// Android exige de connaître toutes les pistes avant la première image : ce qui arrive plus tôt
// attend en mémoire.
class Mp4File {
public:
    // `startUs` : l'instant zéro du fichier, sur l'horloge des encodeurs (CLOCK_MONOTONIC).
    Mp4File(int fd, int tracks, std::int64_t startUs);

    int addTrack(const AMediaFormat* format);
    void giveUpTrack();  // Une piste annoncée ne viendra pas.
    void write(int track, const std::uint8_t* data, const AMediaCodecBufferInfo& info);

    // Faux : plus rien ne s'y écrira, faute de place ou parce qu'il est plein.
    bool writable();

    // Termine le fichier. Faux s'il est vide ou illisible.
    bool close();

private:
    struct Sample {
        int track;
        AMediaCodecBufferInfo info;
        std::vector<std::uint8_t> bytes;
    };
    struct Delete {
        void operator()(AMediaMuxer* muxer) const { AMediaMuxer_delete(muxer); }
    };

    void startIfReady();
    void put(int track, const std::uint8_t* data, AMediaCodecBufferInfo info);

    std::mutex mutex_;
    std::unique_ptr<AMediaMuxer, Delete> muxer_;
    int expected_;
    const std::int64_t startUs_;
    std::vector<std::int64_t> lastUs_;  // Par piste : l'instant de la dernière image écrite.
    std::vector<Sample> waiting_;
    std::int64_t bytes_ = 0;
    bool started_ = false;
    bool failed_ = false;
};

}  // namespace helix
