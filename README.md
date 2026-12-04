# Cream Cloud

Cream Cloud conecta Android y Wii U para transferir partidas guardadas, capturas y otros archivos. Puedes enviar por la red local o guardar respaldos en Google Drive.

## Descargas

| Plataforma | Versión | Archivo |
| --- | --- | --- |
| Android | 0.7 Beta | APK, Android 8.0 o posterior |
| Wii U | 0.5 Alpha | WUHB para Aroma |

Los instaladores se distribuyen en [GitHub Releases](https://github.com/CubyCuboy/Cream-Cloud/releases). Ambas versiones son preliminares.

## Primeros pasos

- **Android.** Instala el APK y abre Cream Cloud. En **LAN**, conecta ambos dispositivos a la misma red y verifica la conexión antes de enviar archivos.
- **Wii U.** Usa Aroma y copia el WUHB a `SD:/wiiu/apps/Crema Cloud/`. Consulta la [guía de Wii U](cremacloud-wiiu/README.md) para configurar Google Drive y compilar la app.
- **Google Drive.** Si usas Nube, vincula tu cuenta desde la app. Para una compilación propia de Wii U, prepara el JSON de OAuth según la guía anterior.

Los respaldos de Wii U se identifican por juego y perfil. Antes de reemplazar una partida en la consola, revisa el juego, la cuenta de destino y la unidad elegida.

## Código fuente

| Carpeta | Contenido |
| --- | --- |
| [androidApp](androidApp/) | Aplicación Android |
| [shared](shared/) | Interfaz y lógica compartidas de Kotlin Multiplatform |
| [cremacloud-wiiu](cremacloud-wiiu/) | Aplicación nativa para Wii U y guía de compilación |
| [docs](docs/) | Arquitectura y protocolo de comunicación |

Para compilar Android, instala Azul JDK 21 y el SDK indicado por la configuración de Gradle. Abre el proyecto en Android Studio o ejecuta `./gradlew :androidApp:assembleRelease`. Para distribuir el APK, fírmalo con la clave de la aplicación.

## Reportar un problema

[Abre un issue](https://github.com/CubyCuboy/Cream-Cloud/issues/new/choose) con la versión de Cream Cloud, el dispositivo, los pasos para reproducirlo y lo que esperabas que ocurriera. Antes de adjuntar registros o capturas, retira tokens de acceso e información personal.
