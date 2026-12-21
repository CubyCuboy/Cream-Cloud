import java.security.KeyStore
import java.security.MessageDigest
import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    alias(libs.plugins.androidApplication)
    alias(libs.plugins.composeCompiler)
}

val creamCloudDebugKey = providers.environmentVariable("CREMACLOUD_DEBUG_KEYSTORE")
    .map { file(it) }
    .orElse(providers.systemProperty("user.home").map { File(it, ".android/debug.keystore") })
val debugCertificateSha256 = "63476f271ba6ef2edff69ffe1b2bfed4ae473c16087f25b3187557ef6828114f"

abstract class VerifyCreamCloudDebugSigning : DefaultTask() {
    @get:Input
    abstract val keystorePath: Property<String>

    @get:Input
    abstract val expectedFingerprint: Property<String>

    @TaskAction
    fun verify() {
        val keystore = File(keystorePath.get())
        check(keystore.isFile) {
            "Falta la clave de depuración de Cream Cloud. Configura CREMACLOUD_DEBUG_KEYSTORE con la ruta al archivo original."
        }
        val certificate = KeyStore.getInstance(keystore, "android".toCharArray())
            .getCertificate("androiddebugkey")
        checkNotNull(certificate) { "El almacén no contiene el certificado androiddebugkey." }
        val fingerprint = MessageDigest.getInstance("SHA-256").digest(certificate.encoded)
            .joinToString("") { "%02x".format(it) }
        check(fingerprint == expectedFingerprint.get()) {
            "El certificado de depuración no es el registrado para Cream Cloud. Usa el almacén original."
        }
    }
}

val verifyCreamCloudDebugSigning = tasks.register<VerifyCreamCloudDebugSigning>("verifyCreamCloudDebugSigning") {
    keystorePath.set(creamCloudDebugKey.get().absolutePath)
    expectedFingerprint.set(debugCertificateSha256)
}

tasks.matching { it.name == "validateSigningDebug" }.configureEach {
    dependsOn(verifyCreamCloudDebugSigning)
}

kotlin {
    compilerOptions {
        jvmTarget = JvmTarget.JVM_11
    }
}
dependencies {
    implementation(project(":shared"))
    implementation(libs.compose.foundation)
    implementation(libs.compose.material3)

    implementation(libs.androidx.activity.compose)
    implementation(libs.androidx.core.ktx)

    implementation(libs.compose.uiToolingPreview)
    debugImplementation(libs.compose.uiTooling)
}

androidComponents {
    onVariants { variant ->
        variant.outputs.forEach { output ->
            output.outputFileName.set("Cream Cloud-${variant.name}.apk")
        }
    }
}

tasks.named("preBuild") {
    dependsOn(rootProject.tasks.named("generateCreamCloudIcons"))
}

android {
    sourceSets.getByName("main").res.directories.add(
        rootProject.layout.buildDirectory.dir("generated/creamCloudIcons/android").get().asFile.absolutePath
    )
    namespace = "com.cremacloud"
    compileSdk = libs.versions.android.compileSdk.get().toInt()

    defaultConfig {
        applicationId = "com.cremacloud"
        minSdk = libs.versions.android.minSdk.get().toInt()
        targetSdk = libs.versions.android.targetSdk.get().toInt()
        versionCode = providers.gradleProperty("creamCloud.androidVersionCode").get().toInt()
        versionName = providers.gradleProperty("creamCloud.releaseVersion").get()
    }
    androidResources { noCompress += "wav" }
    packaging {
        resources {
            excludes += "/META-INF/{AL2.0,LGPL2.1}"
        }
    }
    signingConfigs {
        getByName("debug") {
            storeFile = creamCloudDebugKey.get()
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
    }
    buildTypes {
        debug {
            signingConfig = signingConfigs.getByName("debug")
        }
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    buildFeatures {
        compose = true
    }
}