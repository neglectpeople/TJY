// Top-level build file where you can add configuration options common to all sub-projects/modules.
//
// AGP 9.x ships with Kotlin support built-in, so we do NOT apply a Kotlin
// Gradle plugin here. Applying `org.jetbrains.kotlin.android` on top of AGP 9
// causes: "Cannot add extension with name 'kotlin'".
plugins {
    alias(libs.plugins.android.application) apply false
}
