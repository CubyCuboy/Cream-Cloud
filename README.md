# CreamCloud

CreamCloud ayuda a transferir y respaldar partidas guardadas, capturas y otros archivos. Puedes transferir por LAN o guardar respaldos en Google Drive. El proyecto incluye clientes para Android, Windows y Wii U; cada plataforma tiene su propio estado de publicación.

## Estado del proyecto y descargas

| Plataforma | Estado actual | Descarga |
| --- | --- | --- |
| Android | **1.0.2 Beta**, cliente de pruebas. Android 8.0 o posterior. | [APK firmado](https://github.com/CubyCuboy/Cream-Cloud/releases/download/creamcloud-preview/CreamCloud-Android.apk) · [Canal de pruebas](https://github.com/CubyCuboy/Cream-Cloud/releases/tag/creamcloud-preview) |
| Windows | **1.0.2 Beta**, instalador de pruebas. | [Descargar MSI](https://github.com/CubyCuboy/Cream-Cloud/releases/download/creamcloud-preview/CreamCloud-Windows.msi) · [Canal de pruebas](https://github.com/CubyCuboy/Cream-Cloud/releases/tag/creamcloud-preview) |
| Wii U | **0.9.1 Beta**, rediseño, asistente y actualizador. Pendiente validar reproducción y actualización OTA en hardware real. | [WUHB Aroma](https://github.com/CubyCuboy/Cream-Cloud/releases/download/wiiu-v0.9.1/Cream-Cloud-WiiU-0.9.1.wuhb) · [Notas de versión](https://github.com/CubyCuboy/Cream-Cloud/releases/tag/wiiu-v0.9.1) |

Consulta [GitHub Releases](https://github.com/CubyCuboy/Cream-Cloud/releases) para distinguir los archivos publicados de las compilaciones locales de desarrollo. El MSI de pruebas no tiene firma Authenticode de publicador; el actualizador de Windows no lo ejecuta automáticamente.

## Primeros pasos

- **Android:** instala el APK y sigue el asistente de primer inicio. Si ya tienes una beta oficial con el mismo certificado, puedes actualizar conservando tus datos. Desde Ajustes → Actualizaciones consulta el canal de pruebas y verifica la descarga.
- **Windows:** el instalador ofrece accesos directos opcionales en el Escritorio y menú Inicio. Configura tus preferencias con el asistente. No se omite ninguna advertencia de seguridad del sistema.
- **Wii U:** con Aroma, para instalación nueva copia el WUHB a `SD:/wiiu/apps/Cream_Cloud/Cream_Cloud.wuhb`, conservando ese nombre. Si ya tienes CreamCloud, utiliza la actualización interna o sustituye exactamente tu ejecutable previo con respaldo; no crees un segundo icono. Sigue la [guía Wii U](cremacloud-wiiu/README.md).
- **LAN:** conecta ambos equipos a la misma red local y verifica el enlace antes de transferir. **Google Drive:** vincula tu cuenta desde Nube. En Wii U aporta tu propia configuración OAuth para Drive, que es opcional para LAN.
- **Créditos:** [recursos, autores y licencias](docs/THIRD-PARTY-CREDITS.md), [música del sistema](docs/SYSTEM-MUSIC.md). La pista inicial de la edición pública es Morning Pour (CC0).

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
