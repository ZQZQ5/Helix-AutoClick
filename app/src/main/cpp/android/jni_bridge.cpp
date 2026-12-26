// Pont entre NativeBridge.java et App. Aucune logique ici.

#include <android/api-level.h>
#include <android/bitmap.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <chrono>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "android/image_file.h"
#include "android/jvm.h"
#include "android/screen_recorder.h"
#include "app/app.h"
#include "engine/swipe_path.h"

namespace {

using namespace helix;

jclass gBridge = nullptr;
App* gApp = nullptr;  // Vit autant que le processus.
Recording gRecording;  // Ce qui a été demandé, le temps qu'Android obtienne l'accord.
std::unique_ptr<ScreenRecorder> gRecorder;
std::mutex gRecorderMutex;  // Terminé sur un autre thread que celui qui le met en pause.

struct Methods {
    jmethodID dispatchGesture;
    jmethodID directClick;
    jmethodID setNodeAccess;
    jmethodID callBack;
    jmethodID syncWindows;
    jmethodID requestFrame;
    jmethodID watchScreen;
    jmethodID captureForPick;
    jmethodID takeScreenshot;
    jmethodID startRecording;
    jmethodID stopRecording;
    jmethodID openServiceSettings;
    jmethodID openAppInfo;
    jmethodID openHome;
    jmethodID watchApps;
    jmethodID askAppInFront;
    jmethodID hapticTick;
    jmethodID appVersion;
    jmethodID checkForUpdate;
    jmethodID installUpdate;
    jmethodID renderText;
} gMethods;

std::string toString(JNIEnv* env, jstring text) {
    const char* chars = env->GetStringUTFChars(text, nullptr);
    if (chars == nullptr) return {};
    std::string copy = chars;
    env->ReleaseStringUTFChars(text, chars);
    return copy;
}

// Bitmap verrouillé le temps de la portée.
class LockedBitmap {
public:
    LockedBitmap(JNIEnv* env, jobject bitmap) : env_(env), bitmap_(bitmap) {
        if (bitmap == nullptr ||
            AndroidBitmap_getInfo(env, bitmap, &info_) != ANDROID_BITMAP_RESULT_SUCCESS ||
            AndroidBitmap_lockPixels(env, bitmap, &pixels_) != ANDROID_BITMAP_RESULT_SUCCESS) {
            pixels_ = nullptr;
        }
    }
    ~LockedBitmap() {
        if (pixels_) AndroidBitmap_unlockPixels(env_, bitmap_);
    }
    LockedBitmap(const LockedBitmap&) = delete;
    LockedBitmap& operator=(const LockedBitmap&) = delete;

    void* pixels() const { return pixels_; }
    const AndroidBitmapInfo& info() const { return info_; }
    int width() const { return static_cast<int>(info_.width); }
    int height() const { return static_cast<int>(info_.height); }
    bool isRgba() const { return pixels_ && info_.format == ANDROID_BITMAP_FORMAT_RGBA_8888; }

private:
    JNIEnv* env_;
    jobject bitmap_;
    AndroidBitmapInfo info_{};
    void* pixels_ = nullptr;
};

ScreenImage screenImage(const LockedBitmap& bitmap) {
    return {bitmap.pixels(), bitmap.width(), bitmap.height(), bitmap.info().stride};
}

class AndroidPlatform final : public Platform {
public:
    bool dispatchGesture(const Gesture& gesture) override {
        std::vector<jfloat> points;  // x, y de chaque point, un appui après l'autre
        std::vector<jint> strokes;   // début, durée, nombre de points, par appui
        for (const Stroke& stroke : gesture.strokes) {
            const std::vector<Point> path = strokePath(stroke);
            for (const Point p : path) points.insert(points.end(), {p.x, p.y});
            strokes.insert(strokes.end(), {static_cast<jint>(stroke.start.count()),
                                           static_cast<jint>(stroke.press.count()),
                                           static_cast<jint>(path.size())});
        }
        const auto pointCount = static_cast<jsize>(points.size());
        const auto strokeCount = static_cast<jsize>(strokes.size());
        JNIEnv* env = jvm::env();
        const jvm::LocalRef javaPoints(env, env->NewFloatArray(pointCount));
        const jvm::LocalRef javaStrokes(env, env->NewIntArray(strokeCount));
        if (jvm::failed(env)) return false;
        env->SetFloatArrayRegion(javaPoints.get(), 0, pointCount, points.data());
        env->SetIntArrayRegion(javaStrokes.get(), 0, strokeCount, strokes.data());
        const jboolean accepted = env->CallStaticBooleanMethod(
            gBridge, gMethods.dispatchGesture, static_cast<jlong>(gesture.id), javaPoints.get(),
            javaStrokes.get());
        return !jvm::failed(env) && accepted;
    }
    std::size_t maxStrokes() const override {
        return android_get_device_api_level() >= 30 ? kMaxStrokes : 10;
    }
    void directClick(const DirectClick& click) override {
        call(gMethods.directClick, static_cast<jint>(click.cursorId), click.at.x, click.at.y,
             static_cast<jint>(click.delay.count()));
    }
    void setNodeAccess(bool on) override {
        call(gMethods.setNodeAccess, static_cast<jboolean>(on));
    }
    void callBack() override { call(gMethods.callBack); }
    void syncWindows() override { call(gMethods.syncWindows); }
    void requestFrame(SurfaceId surface) override {
        call(gMethods.requestFrame, static_cast<jint>(surface));
    }
    bool canCaptureScreen() const override {
        static const bool supported = android_get_device_api_level() >= 30;
        return supported;
    }
    void watchScreen(bool on) override {
        call(gMethods.watchScreen, static_cast<jboolean>(on));
    }
    void captureForPick(bool withText) override {
        call(gMethods.captureForPick, static_cast<jboolean>(withText));
    }
    void takeScreenshot(int quality) override {
        call(gMethods.takeScreenshot, static_cast<jint>(quality));
    }
    bool canRecordScreen() const override {
        static const bool supported = android_get_device_api_level() >= 29;
        return supported;
    }
    void startRecording(const Recording& options) override {
        gRecording = options;
        call(gMethods.startRecording, static_cast<jint>(options.sound));
    }
    void stopRecording() override { call(gMethods.stopRecording); }
    void pauseRecording(bool on) override {
        const std::lock_guard lock(gRecorderMutex);
        if (gRecorder) gRecorder->pause(on);
    }
    void openServiceSettings() override { call(gMethods.openServiceSettings); }
    bool mayBlockAccess() const override {
        static const bool restricted = android_get_device_api_level() >= 33;
        return restricted;
    }
    void openAppInfo() override { call(gMethods.openAppInfo); }
    void openHome() override { call(gMethods.openHome); }
    void watchApps(bool on) override { call(gMethods.watchApps, static_cast<jboolean>(on)); }
    void askAppInFront() override { call(gMethods.askAppInFront); }
    void hapticTick() override { call(gMethods.hapticTick); }
    Version appVersion() const override {
        JNIEnv* env = jvm::env();
        const jvm::LocalRef name(env, static_cast<jstring>(env->CallStaticObjectMethod(
                                     gBridge, gMethods.appVersion)));
        if (jvm::failed(env) || name.get() == nullptr) return {};
        return parseVersion(toString(env, name.get())).value_or(Version{});
    }
    void checkForUpdate() override { call(gMethods.checkForUpdate); }
    void installUpdate(const Release& release) override {
        JNIEnv* env = jvm::env();
        const jvm::LocalRef url(env, env->NewStringUTF(release.url.c_str()));
        call(gMethods.installUpdate, url.get(), static_cast<jlong>(release.size));
    }

private:
    template <class... Args>
    void call(jmethodID method, Args... args) {
        JNIEnv* env = jvm::env();
        env->CallStaticVoidMethod(gBridge, method, args...);
        jvm::failed(env);
    }
};

class AndroidTextRasterizer final : public TextRasterizer {
public:
    TextMask rasterize(const std::string& utf8, TextStyle style) override {
        TextMask mask;
        JNIEnv* env = jvm::env();
        const jvm::LocalRef text(env, env->NewStringUTF(utf8.c_str()));
        const jvm::LocalRef metrics(env, env->NewFloatArray(2));
        const jvm::LocalRef bitmap(
            env, env->CallStaticObjectMethod(gBridge, gMethods.renderText, text.get(), style.size,
                                             static_cast<jint>(style.font), style.tracking,
                                             metrics.get()));
        if (jvm::failed(env)) return mask;
        jfloat values[2] = {};
        env->GetFloatArrayRegion(metrics.get(), 0, 2, values);
        mask.advance = values[0];
        mask.baseline = static_cast<int>(values[1]);
        const LockedBitmap locked(env, bitmap.get());
        if (!locked.pixels()) return mask;
        const auto& info = locked.info();
        mask.width = locked.width();
        mask.height = locked.height();
        mask.coverage.reserve(std::size_t{info.width} * info.height);
        const auto* src = static_cast<const std::uint8_t*>(locked.pixels());
        for (std::uint32_t y = 0; y < info.height; ++y, src += info.stride) {
            mask.coverage.insert(mask.coverage.end(), src, src + info.width);
        }
        return mask;
    }
};

// --- Méthodes natives de NativeBridge.java ---------------------------------------------------

void init(JNIEnv* env, jclass, jstring configPath, jstring language) {
    if (gApp) return;
    gApp = new App(std::make_unique<AndroidPlatform>(), std::make_unique<AndroidTextRasterizer>(),
                   toString(env, configPath),
                   toString(env, language) == "fr" ? Language::French : Language::English);
}

void setServiceConnected(JNIEnv*, jclass, jboolean connected) {
    gApp->setServiceConnected(connected);
}

void setScreen(JNIEnv*, jclass, jint w, jint h, jint left, jint top, jint right, jint bottom,
               jfloat density) {
    gApp->setScreen({static_cast<float>(w), static_cast<float>(h)},
                    {static_cast<float>(left), static_cast<float>(top), static_cast<float>(right),
                     static_cast<float>(bottom)},
                    density);
}

void setHomeInsets(JNIEnv*, jclass, jint left, jint top, jint right, jint bottom) {
    gApp->setHomeInsets({static_cast<float>(left), static_cast<float>(top),
                         static_cast<float>(right), static_cast<float>(bottom)});
}

void setAnimated(JNIEnv*, jclass, jboolean animate) { gApp->setAnimated(animate); }

void stopClicking(JNIEnv*, jclass) { gApp->stopClicking(); }

// Même ordre de champs que les constantes d'OverlayWindows.java.
jintArray windows(JNIEnv* env, jclass) {
    std::vector<jint> flat;
    for (const WindowSpec& w : gApp->windows()) {
        flat.insert(flat.end(), {w.surface, static_cast<jint>(w.bounds.x),
                                 static_cast<jint>(w.bounds.y), static_cast<jint>(w.bounds.w),
                                 static_cast<jint>(w.bounds.h), w.touchable, w.opacity, w.keepsAwake});
    }
    const auto size = static_cast<jsize>(flat.size());
    jintArray out = env->NewIntArray(size);
    if (out) env->SetIntArrayRegion(out, 0, size, flat.data());
    return out;
}

jboolean draw(JNIEnv* env, jclass, jint surface, jobject bitmap, jfloat density,
              jfloat fontScale) {
    const LockedBitmap locked(env, bitmap);
    if (!locked.isRgba()) {
        __android_log_print(ANDROID_LOG_ERROR, "Helix", "Bitmap inutilisable, surface %d", surface);
        return JNI_FALSE;
    }
    Canvas canvas(locked.pixels(), locked.width(), locked.height(), locked.info().stride);
    return gApp->draw(surface, canvas, density, fontScale);
}

void touch(JNIEnv*, jclass, jint surface, jint action, jfloat x, jfloat y, jfloat screenX,
           jfloat screenY) {
    gApp->touch(surface, {static_cast<TouchAction>(action), {x, y}, {screenX, screenY}});
}

void gestureFinished(JNIEnv*, jclass, jlong id, jboolean completed) {
    gApp->gestureFinished(static_cast<std::uint64_t>(id), completed);
}

void directFinished(JNIEnv*, jclass, jint cursor, jint result) {
    gApp->directFinished(cursor, static_cast<DirectResult>(result));
}

void userTouched(JNIEnv*, jclass) { gApp->userTouched(); }

void called(JNIEnv*, jclass) { gApp->called(); }

void watchCaptured(JNIEnv* env, jclass, jobject bitmap, jlong requestedAtNanos) {
    const LockedBitmap locked(env, bitmap);
    if (!locked.isRgba()) return;
    // System.nanoTime() et steady_clock lisent la même horloge : CLOCK_MONOTONIC.
    const std::chrono::nanoseconds requestedAt{requestedAtNanos};
#ifndef NDEBUG
    const auto start = std::chrono::steady_clock::now();
#endif
    gApp->watchCaptured(screenImage(locked),
                        App::Time{std::chrono::duration_cast<App::Time::duration>(requestedAt)});
#ifndef NDEBUG
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    __android_log_print(ANDROID_LOG_DEBUG, "HelixCapture", "lue en %.1f ms", took.count());
#endif
}

void pickCaptured(JNIEnv* env, jclass, jobject bitmap) {
    const LockedBitmap locked(env, bitmap);
    const ScreenImage image = screenImage(locked);
    gApp->pickCaptured(locked.isRgba() ? &image : nullptr);
}

// Cinq entiers par mot : sa ligne, puis gauche, haut, droite et bas, en pixels d'écran.
Words toWords(JNIEnv* env, jobjectArray texts, jintArray places) {
    constexpr std::size_t kFields = 5;
    const auto count = static_cast<std::size_t>(env->GetArrayLength(texts));
    std::vector<jint> at(count * kFields);
    if (static_cast<std::size_t>(env->GetArrayLength(places)) < at.size()) return {};
    env->GetIntArrayRegion(places, 0, static_cast<jsize>(at.size()), at.data());
    Words words;
    words.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const jvm::LocalRef text(
            env, static_cast<jstring>(env->GetObjectArrayElement(texts, static_cast<jsize>(i))));
        const jint* p = &at[i * kFields];
        const auto x = static_cast<float>(p[1]), y = static_cast<float>(p[2]);
        words.push_back({toString(env, text.get()),
                         {x, y, static_cast<float>(p[3]) - x, static_cast<float>(p[4]) - y},
                         p[0]});
    }
    return words;
}

jintArray textArea(JNIEnv* env, jclass, jint width, jint height) {
    const std::optional<Rect> area =
        gApp->textArea({static_cast<float>(width), static_cast<float>(height)});
    if (!area) return nullptr;
    const jint flat[] = {static_cast<jint>(area->x), static_cast<jint>(area->y),
                         static_cast<jint>(area->w), static_cast<jint>(area->h)};
    jintArray out = env->NewIntArray(4);
    if (out) env->SetIntArrayRegion(out, 0, 4, flat);
    return out;
}

void textRead(JNIEnv* env, jclass, jobjectArray texts, jintArray places, jint width, jint height,
              jlong requestedAtNanos) {
    const std::chrono::nanoseconds requestedAt{requestedAtNanos};
    gApp->textRead(toWords(env, texts, places), {static_cast<float>(width), static_cast<float>(height)},
                   App::Time{std::chrono::duration_cast<App::Time::duration>(requestedAt)});
}

void pickRead(JNIEnv* env, jclass, jobjectArray texts, jintArray places) {
    if (texts == nullptr) return gApp->pickRead(nullptr);
    const Words words = toWords(env, texts, places);
    gApp->pickRead(&words);
}

void screenshotTaken(JNIEnv*, jclass) { gApp->screenshotTaken(); }

void screenshotDone(JNIEnv*, jclass, jboolean saved) { gApp->screenshotDone(saved); }

jboolean writeScreen(JNIEnv* env, jclass, jobject screen, jint dataSpace, jint quality, jint fd) {
    return writeImage(env, screen, dataSpace, quality, fd);
}

jboolean writeCopy(JNIEnv* env, jclass, jobject bitmap, jint dataSpace, jint quality, jint fd) {
    const LockedBitmap locked(env, bitmap);
    if (!locked.pixels()) return JNI_FALSE;
    AndroidBitmapInfo info = locked.info();
    info.flags = ANDROID_BITMAP_FLAGS_ALPHA_OPAQUE;
    return writeImage(info, locked.pixels(), dataSpace, quality, fd);
}

jobject startRecorder(JNIEnv* env, jclass, jint fd, jint width, jint height, jobject sound,
                      jintArray size) {
    std::unique_ptr<SoundSource> source;
    if (sound) source = std::make_unique<SoundSource>(env, sound);
    const std::lock_guard lock(gRecorderMutex);
    gRecorder = ScreenRecorder::start(fd, {static_cast<float>(width), static_cast<float>(height)},
                                      gRecording, std::move(source));
    if (!gRecorder) return nullptr;
    const jint chosen[] = {gRecorder->format().width, gRecorder->format().height};
    env->SetIntArrayRegion(size, 0, 2, chosen);
    if (__builtin_available(android 26, *)) {
        return ANativeWindow_toSurface(env, gRecorder->surface());
    }
    return nullptr;
}

jboolean recorderAlive(JNIEnv*, jclass) {
    const std::lock_guard lock(gRecorderMutex);
    return gRecorder && gRecorder->alive();
}

jboolean finishRecorder(JNIEnv*, jclass) {
    std::unique_ptr<ScreenRecorder> last;
    {
        const std::lock_guard lock(gRecorderMutex);
        last = std::move(gRecorder);
    }
    return last && last->finish();  // Peut durer : sans bloquer le thread principal.
}

void recordingStarted(JNIEnv*, jclass) { gApp->recordingStarted(); }

void recordingStopped(JNIEnv*, jclass, jint end) {
    gApp->recordingStopped(static_cast<App::RecordingEnd>(end));
}

void homeOpened(JNIEnv*, jclass) { gApp->homeOpened(); }

void appInFront(JNIEnv* env, jclass, jstring package, jstring label) {
    gApp->appInFront({toString(env, package), toString(env, label)});
}

void releaseFound(JNIEnv* env, jclass, jstring tag, jstring notes, jstring url, jlong size) {
    const std::optional<Version> version = parseVersion(toString(env, tag));
    if (!version) {  // Version d'essai, ou étiquette qui n'en est pas une.
        gApp->updateSearchFailed();
        return;
    }
    gApp->releaseFound({*version, toString(env, notes), toString(env, url), size});
}

void updateSearchFailed(JNIEnv*, jclass) { gApp->updateSearchFailed(); }

void updateDownloaded(JNIEnv*, jclass, jlong bytes) { gApp->updateDownloaded(bytes); }

void updateInstalling(JNIEnv*, jclass) { gApp->updateInstalling(); }

void updateStopped(JNIEnv*, jclass, jboolean failed) { gApp->updateStopped(failed); }

template <class F>
JNINativeMethod native(const char* name, const char* signature, F* function) {
    return {name, signature, reinterpret_cast<void*>(function)};
}

}  // namespace

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*) {
    jvm::init(vm);
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;

    jclass local = env->FindClass("com/helix/autoclick/NativeBridge");
    if (!local) return JNI_ERR;
    gBridge = static_cast<jclass>(env->NewGlobalRef(local));

    const JNINativeMethod natives[] = {
        native("init", "(Ljava/lang/String;Ljava/lang/String;)V", init),
        native("setServiceConnected", "(Z)V", setServiceConnected),
        native("setScreen", "(IIIIIIF)V", setScreen),
        native("setHomeInsets", "(IIII)V", setHomeInsets),
        native("setAnimated", "(Z)V", setAnimated),
        native("stopClicking", "()V", stopClicking),
        native("windows", "()[I", windows),
        native("draw", "(ILandroid/graphics/Bitmap;FF)Z", draw),
        native("touch", "(IIFFFF)V", touch),
        native("gestureFinished", "(JZ)V", gestureFinished),
        native("directFinished", "(II)V", directFinished),
        native("userTouched", "()V", userTouched),
        native("called", "()V", called),
        native("watchCaptured", "(Landroid/graphics/Bitmap;J)V", watchCaptured),
        native("pickCaptured", "(Landroid/graphics/Bitmap;)V", pickCaptured),
        native("textArea", "(II)[I", textArea),
        native("textRead", "([Ljava/lang/String;[IIIJ)V", textRead),
        native("pickRead", "([Ljava/lang/String;[I)V", pickRead),
        native("screenshotTaken", "()V", screenshotTaken),
        native("screenshotDone", "(Z)V", screenshotDone),
        native("writeImage", "(Landroid/hardware/HardwareBuffer;III)Z", writeScreen),
        native("writeImage", "(Landroid/graphics/Bitmap;III)Z", writeCopy),
        native("startRecorder", "(IIILandroid/media/AudioRecord;[I)Landroid/view/Surface;",
               startRecorder),
        native("recorderAlive", "()Z", recorderAlive),
        native("finishRecorder", "()Z", finishRecorder),
        native("recordingStarted", "()V", recordingStarted),
        native("recordingStopped", "(I)V", recordingStopped),
        native("homeOpened", "()V", homeOpened),
        native("appInFront", "(Ljava/lang/String;Ljava/lang/String;)V", appInFront),
        native("releaseFound", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;J)V",
               releaseFound),
        native("updateSearchFailed", "()V", updateSearchFailed),
        native("updateDownloaded", "(J)V", updateDownloaded),
        native("updateInstalling", "()V", updateInstalling),
        native("updateStopped", "(Z)V", updateStopped),
    };
    if (env->RegisterNatives(gBridge, natives, std::size(natives)) != JNI_OK) return JNI_ERR;

    gMethods.dispatchGesture = env->GetStaticMethodID(gBridge, "dispatchGesture", "(J[F[I)Z");
    gMethods.directClick = env->GetStaticMethodID(gBridge, "directClick", "(IFFI)V");
    gMethods.setNodeAccess = env->GetStaticMethodID(gBridge, "setNodeAccess", "(Z)V");
    gMethods.callBack = env->GetStaticMethodID(gBridge, "callBack", "()V");
    gMethods.syncWindows = env->GetStaticMethodID(gBridge, "syncWindows", "()V");
    gMethods.requestFrame = env->GetStaticMethodID(gBridge, "requestFrame", "(I)V");
    gMethods.watchScreen = env->GetStaticMethodID(gBridge, "watchScreen", "(Z)V");
    gMethods.captureForPick = env->GetStaticMethodID(gBridge, "captureForPick", "(Z)V");
    gMethods.takeScreenshot = env->GetStaticMethodID(gBridge, "takeScreenshot", "(I)V");
    gMethods.startRecording = env->GetStaticMethodID(gBridge, "startRecording", "(I)V");
    gMethods.stopRecording = env->GetStaticMethodID(gBridge, "stopRecording", "()V");
    gMethods.openServiceSettings = env->GetStaticMethodID(gBridge, "openServiceSettings", "()V");
    gMethods.openAppInfo = env->GetStaticMethodID(gBridge, "openAppInfo", "()V");
    gMethods.watchApps = env->GetStaticMethodID(gBridge, "watchApps", "(Z)V");
    gMethods.askAppInFront = env->GetStaticMethodID(gBridge, "askAppInFront", "()V");
    gMethods.openHome = env->GetStaticMethodID(gBridge, "openHome", "()V");
    gMethods.hapticTick = env->GetStaticMethodID(gBridge, "hapticTick", "()V");
    gMethods.appVersion = env->GetStaticMethodID(gBridge, "appVersion", "()Ljava/lang/String;");
    gMethods.checkForUpdate = env->GetStaticMethodID(gBridge, "checkForUpdate", "()V");
    gMethods.installUpdate =
        env->GetStaticMethodID(gBridge, "installUpdate", "(Ljava/lang/String;J)V");
    gMethods.renderText = env->GetStaticMethodID(
        gBridge, "renderText", "(Ljava/lang/String;FIF[F)Landroid/graphics/Bitmap;");
    return env->ExceptionCheck() ? JNI_ERR : JNI_VERSION_1_6;
}
