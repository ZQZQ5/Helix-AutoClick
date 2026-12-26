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

// Clé de signature, propre à la machine qui publie et jamais envoyée sur GitHub : sans elle,
// « release » se compile sans être signé.
val signingFile = rootProject.file("keystore.properties")
val signing = Properties().apply {
    if (signingFile.exists()) signingFile.inputStream().use { load(it) }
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
        versionCode = 12
        versionName = "0.0.12"
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                // Les fonctions plus récentes que minSdk se chargent si le téléphone les a.
                arguments += listOf("-DANDROID_STL=c++_static", "-DANDROID_WEAK_API_DEFS=ON")
            }
        }
    }

    signingConfigs {
        if (signingFile.exists()) {
            create("release") {
                storeFile = rootProject.file(signing.getProperty("storeFile"))
                storePassword = signing.getProperty("storePassword")
                keyAlias = signing.getProperty("keyAlias")
                keyPassword = signing.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        release {
            // Le Java tient en quelques classes appelées depuis le C++ : rien à gagner à le réduire.
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("release")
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
