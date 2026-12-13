// LibertyRecomp Android — root settings.
//
// Single-module Gradle project. The `app` module wraps the native
// libLibertyRecomp.so (built by CMake via `externalNativeBuild`) in an APK.

pluginManagement {
    repositories {
        google()
        maven { url = uri("https://maven-central.storage-download.googleapis.com/maven2/") }
        mavenCentral()
        gradlePluginPortal()
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        maven { url = uri("https://maven-central.storage-download.googleapis.com/maven2/") }
        mavenCentral()
    }
}

rootProject.name = "LibertyRecomp"
include(":app")
