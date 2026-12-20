plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

// Version: mtools/VERSION (release tag mtools-android-vX.Y.Z).
val appVersion = project.file("VERSION").readText().trim()

android {
    namespace = "io.github.catdesufr.catberry.mtools"
    compileSdk = 35
    buildToolsVersion = "35.0.0"
    defaultConfig {
        applicationId = "io.github.catdesufr.catberry.mtools"
        minSdk = 26
        targetSdk = 35
        versionName = appVersion
        versionCode = appVersion.split(".").fold(0) { acc, p -> acc * 100 + p.toInt() }
    }
    signingConfigs {
        create("release") {
            System.getenv("KEYSTORE")?.let { storeFile = file(it) }
            storePassword = System.getenv("KEY_PASS")
            keyAlias = "catberry"
            keyPassword = System.getenv("KEY_PASS")
        }
    }
    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("release")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
    buildFeatures { compose = true }
}

dependencies {
    implementation(project(":touch"))
}
