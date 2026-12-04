# Cream Cloud para Wii U

Instala [Aroma](https://aroma.foryour.cafe/) en la Wii U. Copia el ejecutable a la SD en `wiiu/apps/Crema Cloud/Cream Cloud.wuhb` y abre Cream Cloud desde el menú de Wii U.

## Google Drive

La configuración de OAuth es opcional para usar LAN y los archivos locales. Para vincular Drive, crea un cliente de tipo TV y dispositivos de entrada limitada en Google Cloud y habilita Google Drive API. Cream Cloud solicita el permiso `drive.file`.

1. Guarda el JSON descargado de Google Cloud como `creamcloud-wiiu-oauth.json`. También puedes completar la plantilla `creamcloud-wiiu-oauth.example.json`.
2. Copia el JSON junto al ejecutable en `wiiu/apps/Crema Cloud/` y vuelve a abrir la app. La app usa la carpeta del ejecutable si el lanzador proporciona su ruta.
3. En Nube, elige **Vincular** y sigue las instrucciones del código o QR.

El archivo OAuth y la sesión local se mantienen fuera de Git y del ejecutable distribuido.

## Compilación

Usa un entorno de devkitPro con devkitPPC, WUT, Wii U tools, CMake y las dependencias de Wii U SDL2, SDL2_ttf, libcurl y libpng. Instala los paquetes de portlibs y sus dependencias con el gestor de devkitPro. Desde la raíz del repositorio, en la terminal de devkitPro:

```sh
powerpc-eabi-cmake -S cremacloud-wiiu -B cremacloud-wiiu/build -DCMAKE_BUILD_TYPE=Release
cmake --build cremacloud-wiiu/build
```

El archivo que se distribuye es `cremacloud-wiiu/build/Cream Cloud.wuhb`. Para un paquete personal puedes aportar tu propio `content/background.pcm` y activar `CREAM_BUNDLE_LOCAL_MUSIC`. El archivo debe tener el formato PCM estéreo S16LE a 24 kHz que espera el reproductor. Los MP3 de usuario se pueden añadir desde Ajustes.

Los avisos y licencias de componentes y recursos se encuentran junto a sus fuentes, en `third_party/` y en `content/`.
