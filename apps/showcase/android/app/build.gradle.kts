plugins {
    id("com.android.application")
}

android {
    namespace = "com.matyankass.d3showcase"
    compileSdk = 35
    // CI passes the runner's NDK (-Pd3.ndkVersion=...); locally the AGP default is used.
    (project.findProperty("d3.ndkVersion") as String?)?.let { ndkVersion = it }

    defaultConfig {
        applicationId = "com.matyankass.d3showcase"
        minSdk = 28
        targetSdk = 35
        versionCode = (project.findProperty("d3.versionCode") as String?)?.toInt() ?: 1
        versionName = "0.6.0"
        ndk { abiFilters += listOf("arm64-v8a") }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DANDROID_STL=c++_static", "-DD3_BUILD_TESTS=OFF", "-DD3_BUILD_DESKTOP=OFF")
                targets += "d3showcase"
            }
        }
    }

    // A debug key that is not in the repository; CI makes a new one for every build (see build.yml).
    // It is NOT a release key: never use it for anything published to a store.
    signingConfigs {
        create("showcase") {
            storeFile = file("../debug.keystore")
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
    }

    buildTypes {
        // Native code must be optimised even for test builds: use release + the debug key.
        getByName("release") {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("showcase")
        }
        getByName("debug") {
            signingConfig = signingConfigs.getByName("showcase")
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
