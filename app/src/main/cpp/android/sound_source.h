#pragma once

#include <jni.h>

#include <cstdint>
#include <vector>

namespace helix {

// Le son à enregistrer, sur 16 bits : un AudioRecord, seul moyen d'entendre ce que jouent les
// applis (le NDK n'en offre aucun).
class SoundSource {
public:
    static constexpr int kFrames = 1024;  // Par lecture : une trame AAC, environ 21 ms.

    // `record` : un android.media.AudioRecord prêt, que cet objet libère à la fin.
    SoundSource(JNIEnv* env, jobject record);
    ~SoundSource();
    SoundSource(const SoundSource&) = delete;
    SoundSource& operator=(const SoundSource&) = delete;

    int rate() const { return rate_; }
    int channels() const { return channels_; }

    bool start();
    // Attend le prochain morceau. Sa taille en octets ; 0 ou moins une fois arrêté.
    int read();
    const std::uint8_t* data() const { return bytes_.data(); }
    void stop();  // Tout thread : interrompt aussi read().

private:
    jobject record_;
    jobject buffer_;  // Un ByteBuffer posé sur bytes_.
    std::vector<std::uint8_t> bytes_;
    int rate_ = 0;
    int channels_ = 0;
    jmethodID read_;
    jmethodID stop_;
};

}  // namespace helix
