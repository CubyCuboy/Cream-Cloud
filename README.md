# CreamCloud

CreamCloud ayuda a transferir y respaldar partidas guardadas, capturas y otros archivos. Puedes transferir por LAN o guardar respaldos en Google Drive. El proyecto incluye clientes para Android, Windows y Wii U; cada plataforma tiene su propio estado de publicación.

## Estado del proyecto y descargas

| Plataforma | Estado actual | Descarga |
| --- | --- | --- |
| Android | **1.0.1 Beta 1**, publicada. Requiere Android 8.0 o posterior. | [Descargar APK firmado](https://github.com/CubyCuboy/Cream-Cloud/releases/download/android-v1.0.1-beta.1/CreamCloud-Android-1.0.1-beta.1.apk) · [Notas de la beta](https://github.com/CubyCuboy/Cream-Cloud/releases/tag/android-v1.0.1-beta.1) |
| Windows | Cliente de escritorio en desarrollo. Hay compilaciones de prueba, pero todavía no hay un instalador público. | Sin descarga oficial por ahora. |
| Wii U | **0.5 Alpha** es la última versión pública. El rediseño nativo posterior aún no está publicado ni validado por completo en consola. | [Descargar WUHB para Aroma](https://github.com/CubyCuboy/Cream-Cloud/releases/download/wiiu-v0.5-alpha/Cream-Cloud-WiiU-0.5-alpha.wuhb) · [Notas de la alpha](https://github.com/CubyCuboy/Cream-Cloud/releases/tag/wiiu-v0.5-alpha) |

Consulta [GitHub Releases](https://github.com/CubyCuboy/Cream-Cloud/releases) para distinguir los archivos publicados de las compilaciones locales de desarrollo. La beta de Android no incluye una nueva versión de Windows ni de Wii U.

## Primeros pasos

- **Android:** instala el APK y sigue el asistente para elegir la carpeta de trabajo. Si ya tienes la 0.7 Beta oficial, el APK de la 1.0.1 Beta 1 usa el mismo identificador y certificado. No necesitas desinstalar primero. En **Ajustes → Actualizaciones** puedes consultar el canal de betas; la app verifica el tamaño y la huella del archivo descargado, pero no lo instala automáticamente.
- **Wii U:** con Aroma, copia `Cream-Cloud-WiiU-0.5-alpha.wuhb` a `SD:/wiiu/apps/cremacloud/`. Sigue la [guía de Wii U](cremacloud-wiiu/README.md) para configurar Google Drive o compilar tu propia versión.
- **LAN:** conecta ambos equipos a la misma red local y verifica el enlace antes de transferir. **Google Drive:** vincula tu cuenta desde **Nube**. En Wii U necesitas aportar tu propia configuración OAuth para usar Drive; no hace falta para transferir por LAN.

Antes de restaurar en Wii U, conserva una copia de la partida original y comprueba el juego, el perfil y la unidad de destino.

## Código fuente y compilación

| Carpeta | Contenido |
| --- | --- |
| [androidApp](androidApp/) | Aplicación Android |
| [desktopApp](desktopApp/) | Cliente de escritorio para JVM |
| [shared](shared/) | Interfaz y lógica compartidas entre Android y escritorio |
| [cremacloud-wiiu](cremacloud-wiiu/) | Código nativo y guía de compilación para Wii U |
| [docs](docs/) | Arquitectura, protocolo y [canal de actualizaciones](docs/actualizaciones.md) |

Para Android o Windows, usa un JDK 21 y el SDK indicado en Gradle. Para Wii U, consulta los requisitos de devkitPro en la guía de la consola.

```sh
./gradlew :androidApp:assembleDebug
./gradlew :desktopApp:run
./gradlew :shared:jvmTest
```

## Reportar un problema

[Abre un issue](https://github.com/CubyCuboy/Cream-Cloud/issues/new/choose) con la plataforma, versión, dispositivo, pasos para reproducirlo y el resultado esperado. Retira tokens, datos de cuentas y otra información personal antes de adjuntar registros o capturas.
