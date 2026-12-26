#include "android/jvm.h"

namespace helix::jvm {
namespace {
JavaVM* gVm = nullptr;
}

void init(JavaVM* vm) { gVm = vm; }

JNIEnv* env() {
    JNIEnv* env = nullptr;
    if (gVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK) return env;
    struct Attachment {
        JNIEnv* env = nullptr;
        Attachment() { gVm->AttachCurrentThread(&env, nullptr); }
        ~Attachment() { gVm->DetachCurrentThread(); }
    };
    thread_local Attachment attachment;
    return attachment.env;
}

bool failed(JNIEnv* env) {
    if (!env->ExceptionCheck()) return false;
    env->ExceptionDescribe();
    env->ExceptionClear();
    return true;
}

}  // namespace helix::jvm
