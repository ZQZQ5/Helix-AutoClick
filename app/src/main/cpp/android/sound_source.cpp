#include "android/sound_source.h"

#include "android/jvm.h"

namespace helix {
namespace {

jmethodID method(JNIEnv* env, jobject object, const char* name, const char* signature) {
    const jvm::LocalRef type(env, env->GetObjectClass(object));
    return env->GetMethodID(type.get(), name, signature);
}

}  // namespace

SoundSource::SoundSource(JNIEnv* env, jobject record) : record_(env->NewGlobalRef(record)) {
    rate_ = env->CallIntMethod(record_, method(env, record_, "getSampleRate", "()I"));
    channels_ = env->CallIntMethod(record_, method(env, record_, "getChannelCount", "()I"));
    read_ = method(env, record_, "read", "(Ljava/nio/ByteBuffer;I)I");
    stop_ = method(env, record_, "stop", "()V");
    bytes_.resize(static_cast<std::size_t>(kFrames * channels_) * sizeof(std::int16_t));
    const jvm::LocalRef buffer(
        env, env->NewDirectByteBuffer(bytes_.data(), static_cast<jlong>(bytes_.size())));
    buffer_ = env->NewGlobalRef(buffer.get());

    getTimestamp_ = method(env, record_, "getTimestamp", "(Landroid/media/AudioTimestamp;I)I");
    const jvm::LocalRef type(env, env->FindClass("android/media/AudioTimestamp"));
    const jvm::LocalRef stamp(
        env, env->NewObject(type.get(), env->GetMethodID(type.get(), "<init>", "()V")));
    stamp_ = env->NewGlobalRef(stamp.get());
    framePosition_ = env->GetFieldID(type.get(), "framePosition", "J");
    nanoTime_ = env->GetFieldID(type.get(), "nanoTime", "J");
}

SoundSource::~SoundSource() {
    JNIEnv* env = jvm::env();
    env->CallVoidMethod(record_, method(env, record_, "release", "()V"));
    jvm::failed(env);
    env->DeleteGlobalRef(stamp_);
    env->DeleteGlobalRef(buffer_);
    env->DeleteGlobalRef(record_);
}

bool SoundSource::start() {
    JNIEnv* env = jvm::env();
    env->CallVoidMethod(record_, method(env, record_, "startRecording", "()V"));
    if (jvm::failed(env)) return false;
    constexpr jint kRecording = 3;  // AudioRecord.RECORDSTATE_RECORDING
    return env->CallIntMethod(record_, method(env, record_, "getRecordingState", "()I")) ==
           kRecording;
}

int SoundSource::read() {
    JNIEnv* env = jvm::env();
    const jint size =
        env->CallIntMethod(record_, read_, buffer_, static_cast<jint>(bytes_.size()));
    return jvm::failed(env) ? 0 : size;
}

std::optional<std::int64_t> SoundSource::heardAt(std::int64_t frame) const {
    JNIEnv* env = jvm::env();
    constexpr jint kMonotonic = 0;  // AudioTimestamp.TIMEBASE_MONOTONIC
    const jint status = env->CallIntMethod(record_, getTimestamp_, stamp_, kMonotonic);
    if (jvm::failed(env) || status != 0) return std::nullopt;
    const std::int64_t position = env->GetLongField(stamp_, framePosition_);
    return env->GetLongField(stamp_, nanoTime_) / 1000 - (position - frame) * 1'000'000 / rate_;
}

void SoundSource::stop() {
    JNIEnv* env = jvm::env();
    env->CallVoidMethod(record_, stop_);
    jvm::failed(env);
}

}  // namespace helix
