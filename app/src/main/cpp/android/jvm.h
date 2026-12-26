#pragma once

#include <jni.h>

// Accès à la machine Java depuis n'importe quel thread.
namespace helix::jvm {

void init(JavaVM* vm);

// Rattache le thread à la JVM au premier appel, et le détache à sa fin.
JNIEnv* env();

// Vrai si l'appel précédent a levé une exception : elle est notée dans le journal, puis oubliée.
bool failed(JNIEnv* env);

// Référence libérée en fin de portée. Les threads du C++ ne rendent jamais la main à Java : sans
// cela, chaque appel en laisserait derrière lui.
template <class T>
class LocalRef {
public:
    LocalRef(JNIEnv* env, T ref) : env_(env), ref_(ref) {}
    ~LocalRef() { env_->DeleteLocalRef(ref_); }
    LocalRef(const LocalRef&) = delete;
    LocalRef& operator=(const LocalRef&) = delete;

    T get() const { return ref_; }

private:
    JNIEnv* env_;
    T ref_;
};

}  // namespace helix::jvm
