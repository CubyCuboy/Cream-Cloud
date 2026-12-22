# Cream Cloud para Wii U — 0.9 Beta

Instala [Aroma](https://aroma.foryour.cafe/) en Wii U. Copia el WUHB de la publicación a `SD:/wiiu/apps/cremacloud/`. Abre **Cream Cloud** desde el menú. No sobreescribas partidas ni cuentas; conserva una copia previa del ejecutable y los datos.

## Google Drive

La configuración OAuth es opcional para LAN y archivos locales. Para vincular Drive crea un cliente de tipo TV y dispositivos de entrada limitada en Google Cloud y habilita Google Drive API. Cream Cloud solicita `drive.file`. Copia tu propio `creamcloud-wiiu-oauth.json` junto al ejecutable y elige **Nube > Vincular**. El JSON y los registros no se incluyen en Git ni en la publicación.

## Compilación

Instala devkitPro (devkitPPC, WUT, Wii U tools, CMake, SDL2, SDL2_ttf, libcurl, libpng y dependencias de portlibs). Desde el repositorio, con Python 3:

```sh
python -c 'import wave,array,sys; from pathlib import Path; w=wave.open("shared/src/commonMain/composeResources/files/wiiu_audio/coffee_time.wav","rb"); a=array.array("h",w.readframes(w.getnframes())); a.byteswap() if sys.byteorder=="little" else None; Path("cremacloud-wiiu/content/background.pcm").write_bytes(a.tobytes())'
powerpc-eabi-cmake -S cremacloud-wiiu -B cremacloud-wiiu/build -DCMAKE_BUILD_TYPE=Release -DCREAM_LOCAL_WII_POINTER=
cmake --build cremacloud-wiiu/build
```

El paquete generado es `cremacloud-wiiu/build/Cream_Cloud.wuhb`. Para reproducir vídeo y audio con FFmpeg configura además `-DCREAM_FFMPEG_ROOT=<prefijo-ppc>` y `-DCREAM_FFMPEG_AUDIO=ON`. Consulta [VIDEO-WIIU.md](VIDEO-WIIU.md) y los materiales de fuente y relink de la publicación. El cursor propio redistribuible se usa por defecto; no se incluye la textura privada de Nintendo.

## Pruebas y avisos

Los tests de host en `tests` validan lógica y contratos, no los FPS reales del GamePad. Consulta [ACTUALIZACIONES-WIIU.md](ACTUALIZACIONES-WIIU.md) para las actualizaciones y [LOCALIZACION-WIIU.md](LOCALIZACION-WIIU.md) para idiomas. Los avisos y licencias de las dependencias están en `third_party/`, `licenses/` y `content/`.

```sh
for f in cremacloud-wiiu/tests/*_check.py; do python "$f" || exit; done
```
