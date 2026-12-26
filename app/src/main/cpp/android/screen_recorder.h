#pragma once

#include <android/native_window.h>
#include <media/NdkMediaCodec.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

#include "android/mp4_file.h"
#include "android/sound_source.h"
#include "core/pauses.h"
#include "core/video_plan.h"

namespace helix {

// Filme l'écran dans un MP4 : H.264, et AAC s'il y a du son. Android dessine l'écran dans
// surface() ; tout le reste se passe ici. Android 8 ou plus récent.
class ScreenRecorder {
public:
    // Prend `fd` et le ferme. Nul si le téléphone n'a aucun encodeur utilisable. `sound` peut être
    // nul ; s'il ne démarre pas, la vidéo est muette.
    static std::unique_ptr<ScreenRecorder> start(int fd, Size screen, const Recording& options,
                                                 std::unique_ptr<SoundSource> sound);
    ~ScreenRecorder();

    ANativeWindow* surface() const { return surface_; }
    const VideoFormat& format() const { return format_; }

    // Faux dès que la vidéo n'avance plus : fichier plein, ou encodeur repris par le système. Il
    // faut alors appeler finish(), pour sauver ce qui est déjà filmé.
    bool alive() const { return !videoEnded_ && file_->writable(); }
    // Tout thread. Ce qui se passe pendant une pause n'est ni gardé, ni compté.
    void pause(bool on);
    // Termine le fichier, ce qui prend un instant. Faux s'il n'est pas lisible. Une seule fois.
    bool finish();

private:
    struct Delete {
        void operator()(AMediaCodec* codec) const { AMediaCodec_delete(codec); }
    };
    using Codec = std::unique_ptr<AMediaCodec, Delete>;
    enum class Pulled { Nothing, Something, End };

    ScreenRecorder(int fd) : fd_(fd) {}
    bool openVideo(const VideoFormat& format);
    bool openSound(std::unique_ptr<SoundSource> source);
    void runVideo();
    void runSound();
    void feedSound(int bytes, std::int64_t timeUs, int& track);
    void suspendVideo(bool on);
    // Range l'image ou le son à sa place dans la vidéo. Faux s'il ne doit pas y être.
    bool place(AMediaCodecBufferInfo& info, bool video);
    // Passe au fichier ce que l'encodeur a terminé.
    Pulled pull(AMediaCodec* codec, int& track, std::int64_t waitUs);
    // Attend la fin de l'encodeur, sans rester bloqué s'il ne la dit jamais.
    void drain(AMediaCodec* codec, int& track);

    int fd_;
    VideoFormat format_;
    Codec video_;
    ANativeWindow* surface_ = nullptr;
    Codec sound_;
    std::unique_ptr<SoundSource> source_;
    std::unique_ptr<Mp4File> file_;
    std::mutex pausesMutex_;
    Pauses pauses_;
    bool needsKeyFrame_ = false;  // Thread de la vidéo seulement.
    std::atomic<bool> stopping_{false};
    std::atomic<bool> videoEnded_{false};
    std::atomic<bool> filmed_{false};  // Au moins une image est dans le fichier.
    std::thread videoThread_;
    std::thread soundThread_;
};

}  // namespace helix
