# Actualizaciones de CreamCloud para Android

En Ajustes > Actualizaciones, Android puede consultar el canal de pruebas en
GitHub Releases (etiquetas Android con formato android-vX.Y.Z-beta.N) y mostrar la versión publicada.
La descarga verifica el tamaño y la huella SHA-256 del archivo antes de guardarlo;
no instala el APK ni reemplaza la verificación de la firma de Android.

Para la versión 1.0.1 se usa versionCode 4 y el identificador com.cremacloud.
El APK para una actualización debe estar firmado con una clave compatible con
la instalación que se desea actualizar. No subir claves ni APK de depuración
al canal público de actualizaciones.

Generar el archivo de metadatos local, solo con un paquete ya probado:

    python tools/prepare_updates_feed.py --android CreamCloud-Android.apk --android-build 4 --android-version 1.0.1

El archivo resultante y el APK deben pertenecer a la misma publicación.
Este cambio no habilita descarga de actualizaciones en Windows o Wii U.
