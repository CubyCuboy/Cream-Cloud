# Reproducción local en Wii U

La compilación normal no depende del decodificador opcional. Sigue mostrando imágenes, identificando archivos MP4 y permitiendo transferirlos. Si no hay decodificador, la Galería indica que no puede reproducirlos.

El código de vídeo usa las bibliotecas de FFmpeg desde un prefijo **compilado para PowerPC/WUT**, seleccionado con `-DCREAM_FFMPEG_ROOT=<prefijo>`. No uses bibliotecas Windows ni x64 en este parámetro. El candidato lee un único archivo local mediante AVIO, lo limita a H.264 de hasta 1280 × 720, entrega un cuadro a la vez y cancela al cambiar de archivo. Está pensado para empezar por clips cortos en SD; el rendimiento y la compatibilidad de grabaciones reales deben verificarse en consola. La variante habitual sin AAC no reproduce audio de vídeo. Hay una variante nueva con salida estéreo AAC que ya compila y enlaza para PowerPC/WUT. Todavía no se ha verificado la reproducción, sincronía ni rendimiento en consola.

Para preparar el prefijo se está validando FFmpeg 8.1.3 con herramientas PowerPC de devkitPro, demultiplexor MOV, decodificador y parser H.264, libswscale y sin protocolos de red ni programas. No se usaron codecs GPL, ni se habilitó acceso de red desde el lector. La variante AAC añade `-DCREAM_FFMPEG_AUDIO=ON`, libswresample y el decodificador/parser AAC. Conservar el código fuente exacto, avisos de licencia y materiales de re-enlace si se reparte un binario enlazado.

## Comprobación

- Compilación habitual: genera el WUHB sin reproducción.
- Compilación experimental: configura un directorio nuevo con el mismo toolchain y el prefijo FFmpeg; comparar primero ambos binarios.
- En una Wii U, usar un MP4 local H.264 corto, no un respaldo: probar abrir, pausar, continuar, saltar 10 s, salir durante lectura, cambiar de vídeo, pantalla completa y suspender. Repetir con un MP4 incompatible y uno truncado. No probar sobre datos sin copia.
- El test nativo automatizado de interfaz y el del búfer de audio no prueban la reproducción, la sincronía ni la velocidad en Wii U.

## Paquete local multimedia

El paquete de prueba principal se construye con el prefijo local `install-media` (FFmpeg PowerPC/WUT) y audio habilitado. Se mantienen las compilaciones sin FFmpeg como alternativa de desarrollo; esa alternativa transfiere pero no reproduce vídeo.

- Contenedores de vídeo: MP4, M4V, MOV, MKV, WebM y AVI. Códecs incluidos: H.264, MPEG-4 Parte 2 y VP8, hasta 1280 × 720 horizontal o 720 × 1280 vertical (máximo 921.600 píxeles). La extensión no garantiza la reproducción: HEVC, VP9 y AV1 no están incluidos.
- Audio en Galería: MP3, WAV (PCM 16/24 bits), M4A/AAC, FLAC y Ogg/Opus con el códec incluido, hasta 2 canales. La biblioteca de música de fondo importa MP3 y WAV PCM de 16 bits, mono o estéreo.
- Importar al fondo guarda una copia propia en `/wiiu/apps/Cream_Cloud/confi/music` dentro de la SD. La raíz de la SD, `Music` y las carpetas de CreamCloud de multimedia y recibidos se pueden usar de origen. El original no se mueve. Los nombres repetidos reciben un sufijo.
- Prueba física pendiente: comenzar por un MP4 H.264/AAC de 720p, un WebM VP8/Vorbis corto y un MP3 recibido por LAN. Comprobar pausa, salto, cierre y reanudación de la música de fondo. Una vez importada una pista de prueba, retirar solo esa copia de origen y verificar que la biblioteca sigue reproduciéndola tras reabrir la app.

La configuración exacta de FFmpeg se conserva en la primera línea de `media-build/ffbuild/config.log`. En este conjunto mínimo, antes de enlazar CreamCloud se añadió el objeto genérico `libavcodec/bswapdsp.o` al `libavcodec.a` del prefijo (dependencia de `ff_h274_hash_init`). Se enlazó sin modificaciones al código fuente de FFmpeg. No distribuir el paquete público sin preparar los materiales de relink y el código correspondiente.

El visor diferencia un contenedor ilegible, un códec no incluido y una resolución demasiado alta. El diagnóstico de un archivo recibido requiere su muestra o los datos de códec, resolución y audio; MP4 por sí solo no identifica esos datos.

## Motor híbrido (compilación local, sin verificación física)

El visor usa un adaptador propio sobre la API WUT h264.rpl (sin incorporar
código de CoffeeFlix, uFlow ni FFmpeg-wiiu). H.264 Baseline/Main/High de 8
bits en un contenedor con AVCDecoderConfigurationRecord se convierte a
Annex B con límites de longitud, valida memoria alineada y el callback NV12
con pitch/alto acolchado. No se da a la GPU un puntero del decodificador:
el trabajador convierte el NV12 al buzón RGBA8888 de tres superficies;
GX2 escala esa textura. Queda por implementar un shader YUV directo; no se
afirma conversión de color por GPU.

La textura RGBA8888 reemplaza ARGB1555 porque el mapeo de componentes del
renderizador SDL Wii U no es adecuado para el RGB empacado anterior.
Las pruebas locales incluyen barras rojo/verde/azul, blanco/negro, NV12
con relleno, patrón YUV planar y un cuadro H.264 real descodificado.
El adaptador nativo se prueba con WUT simulado y se compila PowerPC;
la reproducción real y el color en pantalla de Wii U no están comprobados.
En caso de error del hardware o de no entregar cuadros, se cierra el
decodificador y se reintenta una vez por software desde la posición
de reproducción o la última búsqueda. Los archivos demasiado grandes para
el decodificador software se rechazan sin modificar los originales.

Límite nativo: hasta 1920 × 1088 de entrada, nivel 4.2, progresivo.
La salida adaptativa nativa se limita a 640 × 360 para el presupuesto de
conversión y escala por GPU; el objetivo es fluidez real, no una garantía
de 720p/30 FPS en consola. El software conserva el límite histórico
1280 × 720 (o vertical 720 × 1280), y admite los códecs de la sección anterior.
Formatos como HEVC, VP9 y AV1 no forman parte del prefijo actual.
No se añade un encoder ni código GPL a FFmpeg. La opción de conversión
debe ejecutarse en otra plataforma y conservar el original.

La configuración exacta de FFmpeg 8.1.3 permanece:
```
--enable-cross-compile --cross-prefix=powerpc-eabi- --arch=ppc --cpu=750
--target-os=none --extra-cflags="-mcpu=750 -meabi -mhard-float -I/opt/devkitpro/wut/include"
--extra-ldflags="-L/opt/devkitpro/wut/lib -specs=/opt/devkitpro/wut/share/wut.specs"
--extra-libs="-lwut -lm" --disable-asm --disable-pthreads --disable-w32threads
--disable-os2threads --disable-programs --disable-doc --disable-network
--disable-autodetect --disable-avdevice --disable-avfilter --disable-everything
--enable-decoder=h264,aac,mpeg4,vp8,mp3,flac,pcm_s16le,pcm_s24le,vorbis,opus
--enable-demuxer=mov,avi,matroska,mp3,wav,flac,ogg,aac
--enable-parser=h264,aac,mpeg4video,vp8,mpegaudio,flac,vorbis,opus
```
Como en el paquete AV anterior, se añadió el objeto genérico bswapdsp
ya compilado (dependencia ff_h274_hash_init) a la biblioteca estática;
ver los materiales de compilación conservados en la máquina local.
Antes de cualquier publicación prepara el código fuente exacto y los
materiales de reenlace LGPL. Los avisos y licencia acompañan el WUHB.

## Cadencia de presentación y diagnóstico (30/60 Hz)

El visor no limita todos los archivos a 30 cuadros: cuando la cadencia
nominal del contenedor es de al menos 50 cuadros/s, solicita presentación a
60 Hz; en los demás casos solicita 30 Hz. Se respeta el PTS individual.
El trabajador dispone de un buzón de tres cuadros: puede convertir y
entregar hasta 34 ms antes del PTS; el hilo de interfaz conserva la imagen
actual hasta que vence el plazo de la siguiente. Si la interfaz está
ocupada, se permite sustituir un cuadro pendiente solamente cuando el
nuevo cuadro ya vence. La búsqueda invalida el contenido pendiente.

La presentación GX2 se planifica desde el comienzo de cada render siguiendo
un plazo fijo, en lugar de sumar una espera íntegra tras el intercambio de
buffers. El video y la barra de progreso se superponen sobre la escena
en caché. Los cambios de temporizador requieren como máximo una
actualización de texto por segundo; repintados de fondo se agrupan,
sin bloquear los cambios de geometría, pausa, búsqueda o diálogos.
El ritmo visual se mantiene aunque falte un cuadro decodificado, pero
**no se cuenta una imagen repetida como un nuevo cuadro de video.**

El registro local `runtime.log` incluye una línea `video-metrics` con
cadencia objetivo, cuadros decodificados, cuadros distintos presentados
y descartes, en cada ventana de cinco segundos; la línea general `present`
incluye todos los refrescos de pantalla. Las pruebas locales simulan el
intercambio a 60 Hz con decodificación lenta y rápida, fechas PTS, pausas,
búsquedas, pérdida de plazos y desbordamiento del reloj. No demuestran
FPS físicos ni sincronía del audio de una Wii U real.

## Optimización de subida y latencia de puntero

La Galería y el mando Wii Remote seleccionado tienen un objetivo continuo
de 30 Hz incluso sin cambios de la escena. Para fuentes de vídeo de alta
frecuencia nominal se conserva 60 Hz. El temporizador solo vuelve a
presentar la escena y capas GPU almacenadas, no rasteriza todo de nuevo.

El renderizador SDL Wii U usa un único DMA si coinciden anchura de bytes,
pitch de origen y pitch del destino; de otra forma copia cada fila. El
buzón prepara las filas RGBA con paso alineado de 64 píxeles, replica el
píxel de borde y crea texturas de dimensiones adaptadas, conservadas para
los cuadros siguientes. La región visible se recorta al escalar. Se evita
compactar píxeles en el hilo de UI; solo se compactan bajo demanda para
capturas/software. No se garantiza que cada GX2 concreto use DMA, pero se
elimina la discrepancia fija 640/paso adaptable. El decodificador tampoco
vuelve a escribir toda la caché NV12 antes de cada cuadro: se limpia al
crear y se invalida justo antes de leer un cuadro que se va a usar.

La estela del Wii Remote agrupa todos los segmentos y extremos redondeados
en dos llamadas SDL_RenderGeometry, con fallback por salida al método
anterior. No crea buffers dinámicos propios por cuadro.

El registro `video-work` informa los microsegundos acumulados de decodificar,
convertir y subir texturas y la cantidad de repintados completos de escena,
por ventana de muestreo. Junto a `video-metrics` permite localizar si el
cuello de botella está en el decodificador, el renderizado o la conversión.

## Medición real y corrección de entrega de cuadros
Los registros de la consola mostraron 148–150 cuadros decodificados en cinco segundos, 141–151 presentaciones, pero solo 51–63 cuadros únicos. No era necesario elevar artificialmente la frecuencia: el productor descartaba o reemplazaba cuadros antes de que el consumidor dibujara y el sondeo de 1 ms podía consumir otra revisión entre presentaciones. Ahora hay una FIFO acotada de dos PTS con cuatro búferes de propiedad exclusiva. Se toma un cuadro solamente al dibujar ambos destinos, con anticipación de 14 ms (30 Hz) o 7 ms (60 Hz) para la próxima presentación. El descarte por frecuencia solo se emplea si la fuente supera realmente la capacidad; el atraso sostenido se corrige contra el mismo reloj de audio. El registro local indica por separado descartes de búsqueda, frecuencia, atraso y PTS regresivos. No se cuentan repeticiones como cuadros únicos. Prueba determinista del productor y consumidor de 30 Hz con variación de llegada y presentación; hace falta volver a medir en Wii U.

### Entrega H.264 y continuidad de audio del visor

En la ruta nativa, el orden de entrega del decodificador no se confunde con
el de presentación. Cada imagen conserva su superficie NV12 hasta después de
la conversión. El visor libera por PTS con el DTS como límite de salida; si
falta DTS, conserva la profundidad de reordenamiento declarada (estimación
acotada si falta). Se drena la cola al terminar y se reinicia al buscar. El
pool crece bajo demanda hasta 18 entradas o 40 MiB, lo que se alcance antes;
ante errores la consola intenta la ruta software existente. El diagnóstico
de PTS invertidos cuenta el orden de entrada anterior a la corrección.
En el audio asociado al vídeo se tolera el pequeño desfase entre lecturas
del reloj y del búfer PCM para no cortar o rellenar cada paquete. No cambia
el mezclador de música de fondo.

Pruebas de host: identidad y orden de B-frames, sin DTS, callback atrasado,
múltiples resultados por callback, flush al final y errores de puntero o
geometría. La cadencia y el sincronismo finales requieren repetir el clip
original en la Wii U física.
