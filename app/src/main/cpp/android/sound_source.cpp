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
}

SoundSource::~SoundSource() {
    JNIEnv* env = jvm::env();
    env->CallVoidMethod(record_, method(env, record_, "release", "()V"));
    jvm::failed(env);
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

void SoundSource::stop() {
    JNIEnv* env = jvm::env();
    env->CallVoidMethod(record_, stop_);
    jvm::failed(env);
}

}  // namespace helix
