import java.util.Properties

plugins {
    id("com.android.application")
}

// Chemin d'un NDK déjà présent sur ce PC, propre à chaque machine : « helix.ndk.path »
// dans local.properties. Sans lui, Gradle utilise le NDK du SDK Android.
val localNdk: String? = Properties().run {
    val file = rootProject.file("local.properties")
    if (file.exists()) file.inputStream().use { load(it) }
    getProperty("helix.ndk.path")
}

android {
    namespace = "com.helix.autoclick"
    compileSdk = 36
    buildToolsVersion = "36.1.0"
    ndkVersion = "26.3.11579264"
    localNdk?.let { ndkPath = it }

    defaultConfig {
        applicationId = "com.helix.autoclick"
        minSdk = 24  // Android 7 : première version qui permet d'envoyer des gestes.
        targetSdk = 36
        versionCode = 2
        versionName = "0.2.0"
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                arguments += "-DANDROID_STL=c++_static"
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        // Le Java se limite au pont vers le C++ : Java 8 suffit, et évite d'exiger un JDK
        // complet (cibler 9 ou plus demande jlink, absent du Java livré avec CLion).
        sourceCompatibility = JavaVersion.VERSION_1_8
        targetCompatibility = JavaVersion.VERSION_1_8
    }
}
