plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}
android {
    namespace = "dev.ember.port"
    compileSdk = 35
    ndkVersion = "27.2.12479018"
    defaultConfig {
        applicationId = "dev.ember.port"
        minSdk = 29
        targetSdk = 35
        versionCode = 8
        versionName = "0.7.0"
        ndk { abiFilters += "arm64-v8a" }
        externalNativeBuild.cmake {
            arguments += listOf("-DANDROID_STL=c++_static", "-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON")
        }
    }
    externalNativeBuild.cmake {
        path = file("src/main/cpp/CMakeLists.txt")
        version = "3.22.1"
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            ndk.debugSymbolLevel = "NONE"
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
        }
    }
    androidResources { noCompress += "rgb565" }
    packaging {
        jniLibs.useLegacyPackaging = true
        resources.excludes += setOf("META-INF/*.kotlin_module")
    }
}
kotlin { jvmToolchain(17) }

android.testOptions.unitTests.isIncludeAndroidResources = true
dependencies {
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.robolectric:robolectric:4.14.1")
}
tasks.withType<Test>().configureEach {
    systemProperty("robolectric.dependency.repo.url", "https://repo.maven.apache.org/maven2")
    listOf("https.proxyHost","https.proxyPort","javax.net.ssl.trustStore").forEach { key ->
        System.getProperty(key)?.let { systemProperty(key,it) }
    }
    maxHeapSize = "1536m"
}

val syncModAssets by tasks.registering(Sync::class) {
    from(rootProject.file("mods")) { into("mods") }
    into(layout.buildDirectory.dir("generated/modAssets"))
}
android.sourceSets["main"].assets.srcDir(layout.buildDirectory.dir("generated/modAssets"))
tasks.named("preBuild") { dependsOn(syncModAssets) }
