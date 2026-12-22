plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
    id("org.jetbrains.kotlin.plugin.serialization")
}

// Version: spotifyao/VERSION (release tag spotifyao-android-vX.Y.Z).
val appVersion = project.file("VERSION").readText().trim()

android {
    namespace = "io.github.catdesufr.catberry.spotifyao"
    compileSdk = 35
    buildToolsVersion = "35.0.0"
    defaultConfig {
        applicationId = "io.github.catdesufr.catberry.spotifyao"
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
    testOptions { unitTests.isReturnDefaultValues = true }
}

dependencies {
    implementation(project(":touch"))  // theme and Section card (the tapping service isn't used)
    implementation("androidx.media3:media3-exoplayer:1.5.0")
    implementation("com.squareup.okhttp3:okhttp:4.12.0")
    implementation("de.sciss:jump3r:1.0.5")  // MP3 encoder (LGPL 2.1, see the Licenses screen)
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
    testImplementation("junit:junit:4.13.2")
}
