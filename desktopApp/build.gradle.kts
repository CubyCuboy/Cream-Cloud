import org.jetbrains.compose.desktop.application.dsl.TargetFormat

plugins {
    alias(libs.plugins.kotlinJvm)
    alias(libs.plugins.composeMultiplatform)
    alias(libs.plugins.composeCompiler)
}

dependencies {
    implementation(project(":shared"))

    implementation(compose.desktop.currentOs)
    implementation(libs.kotlinx.coroutinesSwing)

    implementation(libs.compose.uiToolingPreview)
}

abstract class GenerateCreamCloudUpdateVersion : DefaultTask() {
    @get:Input abstract val buildVersion: Property<String>
    @get:OutputFile abstract val outputFile: RegularFileProperty

    @TaskAction fun generate() {
        val file = outputFile.get().asFile
        file.parentFile.mkdirs()
        file.writeText(buildVersion.get() + "\n")
    }
}

val creamCloudVersion = providers.gradleProperty("creamCloud.releaseVersion").get()
val generateCreamCloudUpdateVersion = tasks.register<GenerateCreamCloudUpdateVersion>("generateCreamCloudUpdateVersion") {
    buildVersion.set(creamCloudVersion)
    outputFile.set(layout.buildDirectory.file("generated/creamCloudUpdates/creamcloud-update-version.txt"))
}
tasks.named<ProcessResources>("processResources") {
    from(generateCreamCloudUpdateVersion.flatMap { it.outputFile })
}

compose.desktop {
    application {
        mainClass = "com.cremacloud.MainKt"

        nativeDistributions {
            targetFormats(TargetFormat.Dmg, TargetFormat.Msi, TargetFormat.Deb)
            packageName = "CremaCloud"
            packageVersion = creamCloudVersion
        }
    }
}