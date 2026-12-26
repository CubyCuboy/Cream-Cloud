# Copias de vídeo compatibles con Wii U

Al enviar un vídeo por LAN a una Wii U verificada, Android y PC ofrecen explícitamente tres opciones: enviar original, convertir y enviar, o cancelar. La conversión se realiza en un directorio temporal exclusivo de la aplicación; la copia se denomina `nombre - Wii U.mp4`. Nunca se altera el original, ni se realiza una conversión automática. Se respetan los límites de transferencia de 50 MiB del flujo actual. Si hay una conexión distinta o se cancela, no se envía el archivo convertido.

## Windows/PC

La aplicación utiliza el ejecutable externo FFmpeg (no enlaza ni redistribuye una copia dentro del paquete). Busca, en este orden:

- Variable de entorno `CREAMCLOUD_FFMPEG` apuntando al ejecutable.
- En Windows, `%LOCALAPPDATA%/CreamCloud/Tools/ffmpeg.exe`.
- `ffmpeg.exe` (Windows) o `ffmpeg` en `PATH`.

Admite un archivo local que FFmpeg pueda abrir; la primera pista de vídeo y, si existe, la primera pista de audio se convierten a H.264 8-bit YUV420 y AAC estéreo, con proporciones conservadas, máximo 1280×720 o 720×1280 en vertical y 30 FPS. Los subtítulos y otras pistas se conservan solamente en el original. Si no hay ejecutable o faltan los encoders, se muestra un aviso, no una conversión ficticia.

FFmpeg: https://ffmpeg.org/download.html — los builds Windows enlazados por su página oficial incluyen los de Gyan: https://www.gyan.dev/ffmpeg/builds/. La instalación auxiliar local es separada de CreamCloud y no cambia el PATH del sistema. Debe verificarse el checksum publicado antes de ejecutarlo. Se conservan las licencias originales del auxiliar.

## Android

El conversor usa MediaExtractor/MediaCodec/MediaMuxer del sistema, sin servicios remotos ni bibliotecas adicionales. Ajusta YUV420 flexible con sus strides, conserva aspecto y orientación; selecciona fotogramas por tiempo hasta 30 FPS. Copia audio AAC mono/estéreo compatible; otras pistas que el sistema decodifique a PCM16 mono/estéreo se convierten a AAC-LC. Si el dispositivo no admite el decodificador, los buffers YUV flexibles o el audio de origen, muestra un error y mantiene intacto el original. La primera pista de vídeo/audio se utiliza igual que PC. Reproducción/decodificación física en consola y pruebas de MediaCodec en cada Android son necesarias para confirmar compatibilidad y fluidez.

No se hace promesa de compatibilidad universal de todos los códecs ni de que un resultado siempre entre en el límite vigente. La barra solo muestra porcentajes derivados de timestamps de conversión; si no se conoce duración, permanece indeterminada.
