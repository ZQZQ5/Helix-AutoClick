#include "android/image_file.h"

#include <android/hardware_buffer.h>
#include <android/hardware_buffer_jni.h>
#include <android/log.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>

#include "core/config.h"

namespace helix {
namespace {

bool append(void* fd, const void* data, std::size_t size) {
    const auto* next = static_cast<const char*>(data);
    while (size > 0) {
        const ssize_t written = write(*static_cast<const int*>(fd), next, size);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;  // Plus de place.
        next += written;
        size -= static_cast<std::size_t>(written);
    }
    return true;
}

// Octets par pixel ; 0 pour un format qu'on ne sait pas écrire.
std::uint32_t describe(std::uint32_t format, AndroidBitmapInfo& info) {
    switch (format) {
        case AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM:
        case AHARDWAREBUFFER_FORMAT_R8G8B8X8_UNORM:
            info.format = ANDROID_BITMAP_FORMAT_RGBA_8888;
            return 4;
        case AHARDWAREBUFFER_FORMAT_R10G10B10A2_UNORM:
            info.format = ANDROID_BITMAP_FORMAT_RGBA_1010102;
            return 4;
        case AHARDWAREBUFFER_FORMAT_R16G16B16A16_FLOAT:
            info.format = ANDROID_BITMAP_FORMAT_RGBA_F16;
            return 8;
        default: return 0;
    }
}

}  // namespace

bool writeImage(const AndroidBitmapInfo& info, const void* pixels, int dataSpace, int quality,
                int fd) {
    if (__builtin_available(android 30, *)) {
        const auto format = quality >= kLossless ? ANDROID_BITMAP_COMPRESS_FORMAT_PNG
                                                 : ANDROID_BITMAP_COMPRESS_FORMAT_JPEG;
        return AndroidBitmap_compress(&info, dataSpace, pixels, format, quality, &fd, append) ==
               ANDROID_BITMAP_RESULT_SUCCESS;
    }
    return false;
}

bool writeImage(JNIEnv* env, jobject hardwareBuffer, int dataSpace, int quality, int fd) {
    if (__builtin_available(android 30, *)) {
        AHardwareBuffer* buffer = AHardwareBuffer_fromHardwareBuffer(env, hardwareBuffer);
        AHardwareBuffer_Desc screen{};
        AHardwareBuffer_describe(buffer, &screen);
        AndroidBitmapInfo info{};
        info.width = screen.width;
        info.height = screen.height;
        info.stride = screen.stride * describe(screen.format, info);  // Donnée en pixels.
        // L'écran n'est jamais transparent : sans cela, un quart de l'image serait inutile.
        info.flags = ANDROID_BITMAP_FLAGS_ALPHA_OPAQUE;
        void* pixels = nullptr;
        if (info.stride == 0 ||
            AHardwareBuffer_lock(buffer, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, nullptr,
                                 &pixels) != 0) {
            __android_log_print(ANDROID_LOG_INFO, "Helix",
                                "Image de l'écran illisible sur place (format %u, usage %llx)",
                                screen.format, static_cast<unsigned long long>(screen.usage));
            return false;
        }
        const bool written = writeImage(info, pixels, dataSpace, quality, fd);
        AHardwareBuffer_unlock(buffer, nullptr);
        return written;
    }
    return false;
}

}  // namespace helix
