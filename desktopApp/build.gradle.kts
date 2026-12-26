import java.io.File
import java.io.OutputStream
import java.nio.file.Files
import java.nio.file.Path
import java.util.zip.ZipFile
import org.jetbrains.compose.desktop.application.tasks.AbstractJPackageTask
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

sourceSets.main {
    resources.srcDir(rootProject.layout.buildDirectory.dir("generated/creamCloudIcons/desktop"))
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
    dependsOn(rootProject.tasks.named("generateCreamCloudIcons"))
}

compose.desktop {
    application {
        mainClass = "com.cremacloud.MainKt"

        nativeDistributions {
            targetFormats(TargetFormat.Dmg, TargetFormat.Msi, TargetFormat.Deb)
            modules("jdk.httpserver", "java.prefs", "java.xml")
            packageName = "Cream Cloud"
            linux {
                packageName = "cream-cloud"
            }
            windows {
                // Preserve the UpgradeCode observed in the shipped 1.0.1 MSI.
                upgradeUuid = "9eede1c0-bd58-3bb0-94cc-4861398e39c6"
                shortcut = true
                menu = true
                menuGroup = "Cream Cloud"
                if (rootProject.file("iconos/paquetes/icono-azul.png").isFile) {
                    iconFile.set(rootProject.layout.buildDirectory.file("generated/creamCloudIcons/installer/cream-cloud.ico"))
                }
            }
            packageVersion = creamCloudVersion
        }
    }
}
// Compose exposes the two shortcut locations but not the jpackage prompt.
// The native Windows installer renders independent checkboxes for both.
// Never pass this option to app-image, Linux or macOS packaging tasks.
tasks.withType<AbstractJPackageTask>().configureEach {
    if (name == "packageMsi" || name == "packageReleaseMsi") {
        freeArgs.add("--win-shortcut-prompt")
        val shortcutPolicy = rootProject.layout.projectDirectory.file("tools/windows/shortcut_preferences.ps1").asFile
        inputs.file(shortcutPolicy)
        val expectedName = "Cream Cloud-$creamCloudVersion.msi"
        doLast {
            val packageFile = outputs.files.asFileTree.matching { include("**/*.msi") }.files
                .single { it.name == expectedName }
            val policyRun = ProcessBuilder("powershell.exe", "-NoLogo", "-NoProfile", "-NonInteractive",
                "-ExecutionPolicy", "RemoteSigned", "-File", shortcutPolicy.absolutePath, "-Msi", packageFile.absolutePath)
                .redirectErrorStream(true).start()
            val output = policyRun.inputStream.bufferedReader().use { it.readText() }
            check(policyRun.waitFor() == 0) { "MSI shortcut configuration failed: $output" }
            logger.lifecycle(output.trim())
        }
    }
}

// Android Studio runs this task without hot reload. The UI keeps reading
// resources long after launch, so never point it at project jars that a
// simultaneous APK/desktop build can rewrite underneath its classloader.
val checkoutForRun = rootProject.layout.projectDirectory.asFile.absolutePath
val desktopObjects = objects
tasks.withType<JavaExec>().matching { it.name == "run" }.configureEach {
    doFirst {
        val snapshot = Files.createTempDirectory("creamcloud-desktop-run-").toFile()
        val stable = classpath.files.mapIndexed { index, input ->
            if (!input.toPath().toAbsolutePath().normalize().startsWith(Path.of(checkoutForRun))) input
            else {
                val target = snapshot.resolve(index.toString()).resolve(input.name)
                if (input.isDirectory) input.copyRecursively(target)
                else if (input.isFile) {
                    input.copyTo(target)
                    if (input.extension == "jar") ZipFile(target).use { zip ->
                        // Reject a jar copied mid-write instead of crashing later in Compose resource loading.
                        zip.entries().asSequence().filterNot { it.isDirectory }.forEach {
                            zip.getInputStream(it).use { stream -> stream.transferTo(OutputStream.nullOutputStream()) }
                        }
                    }
                }
                target
            }
        }
        setClasspath(desktopObjects.fileCollection().from(stable))
        systemProperty("cremacloud.debug.snapshot", snapshot.absolutePath)
        logger.lifecycle("CreamCloud desktop: isolated development classpath ready.")
    }
    doLast {
        val location = systemProperties["cremacloud.debug.snapshot"] as? String
        val expectedParent = File(System.getProperty("java.io.tmpdir")).canonicalFile
        val snapshot = location?.let { File(it).canonicalFile }
        if (snapshot != null && snapshot.parentFile == expectedParent && snapshot.name.startsWith("creamcloud-desktop-run-")) {
            snapshot.walkBottomUp().forEach { it.delete() }
        }
    }
}

