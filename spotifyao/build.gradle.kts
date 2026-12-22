plugins {
    id("com.android.library")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
    id("org.jetbrains.kotlin.plugin.serialization")
}

// spotifyao on the phone: the spotifyao tab of the catberry app.
android {
    namespace = "io.github.catdesufr.catberry.spotifyao"
    compileSdk = 35
    buildToolsVersion = "35.0.0"
    defaultConfig { minSdk = 26 }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
    buildFeatures { compose = true }
    testOptions { unitTests.isReturnDefaultValues = true }
}

dependencies {
    implementation(project(":touch"))  // Section card
    implementation("androidx.media3:media3-exoplayer:1.5.0")
    implementation("com.squareup.okhttp3:okhttp:4.12.0")
    implementation("de.sciss:jump3r:1.0.5")  // MP3 encoder (LGPL 2.1, see the Licenses screen)
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
    testImplementation("junit:junit:4.13.2")
}
