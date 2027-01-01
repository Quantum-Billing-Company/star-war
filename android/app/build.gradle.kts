plugins {
    id("com.android.application")
}

android {
    namespace = "com.quantumbilling.wing"
    compileSdk = 36

    defaultConfig {
        applicationId = "com.quantumbilling.wing"
        // AAudio and Camera2 YUV frames used by the engine need Android 8.0.
        minSdk = 26
        targetSdk = 36
        versionCode = (System.getenv("BUILD_NUMBER") ?: "1").toInt()
        versionName = System.getenv("VERSION_NAME") ?: "1.0.0"
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DANDROID_STL=c++_static")
            }
        }
    }

    externalNativeBuild {
        cmake {
            // The engine's CMakeLists.txt at the repository root builds libwing.so.
            path = file("../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    sourceSets {
        getByName("main") {
            assets.srcDirs("../../assets")
        }
    }

    // Release signing comes from CI secrets (ANDROID_KEYSTORE_*). Without them
    // the release build is signed with the debug key so it still installs.
    val keystorePath = System.getenv("ANDROID_KEYSTORE_PATH")
    signingConfigs {
        if (keystorePath != null && file(keystorePath).exists()) {
            create("release") {
                storeFile = file(keystorePath)
                storeType = System.getenv("ANDROID_KEYSTORE_TYPE") ?: "pkcs12"
                storePassword = System.getenv("ANDROID_KEYSTORE_PASSWORD")
                keyAlias = System.getenv("ANDROID_KEY_ALIAS")
                keyPassword = System.getenv("ANDROID_KEY_PASSWORD")
            }
        }
    }

    buildTypes {
        release {
            signingConfig = signingConfigs.findByName("release") ?: signingConfigs.getByName("debug")
            isMinifyEnabled = false
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    lint {
        checkReleaseBuilds = false
    }

    androidResources {
        // MediaPipe reads its .task models straight from the APK.
        noCompress += listOf("task", "bin")
    }
}

dependencies {
    implementation("com.google.mediapipe:tasks-vision:0.10.+")
}
