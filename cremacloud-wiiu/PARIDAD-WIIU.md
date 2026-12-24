# Criterio de entrega: Wii U coincide con el prototipo HTML aprobado

No usar Windows como referencia visual. No tocar Figma, Actualizaciones ni los datos de la consola.
No publicar un paquete como final mientras alguna comprobación visual o de comportamiento esté pendiente.
Conservar las acciones reales y los controles de consentimiento, nunca las muestras ficticias del prototipo.

| Vista | Ya trasladado | Sigue pendiente |
|---|---|---|
| Inicio | Marco 854×480, navegación lateral, arte del prototipo, portada, seis accesos en cuadrícula | Comparación visual y GamePad en consola; suavidad y foco de la barra lateral |
| LAN | Marco lateral, nodo Wii U, cables por ambos lados, barras, IP local oculta, acceso IPv4, prueba en serie, vinculación sin pantalla antigua y botones Vincular/Cerrar y Ver IP por tarjeta | Geometría según número de equipos, entrada de tarjetas, comparación del pulso y prueba física en ambos sentidos |
| Notch | Cabecera centrada, altura animada, resumen y detalles, pestañas según actividad, pulso con repintado, Avisos separado, fijación de transferencias y preferencias persistentes | Detalles por tarjeta, agrupación manual, lectura/borrado de avisos, gesto y comparación física |
| Guardados | Marco y carrusel de juegos reales, tres capas, L/R, búsqueda, favoritos y fijados compatibles con preferencias anteriores | Comparar el desenfoque y las transiciones; comprobar en consola los respaldos en SD y la revisión de restauración |
| Nube | Marco lateral, tres columnas y estado sin vincular conectados al Drive real | Comparar tipografía, carpetas y errores en consola |
| Galería | Marco lateral, cuadrícula, filtros de fotos/vídeos, visor, carrusel y pantalla completa | Ver controles del GamePad y confirmar audio y rendimiento del MP4 en consola |
| Almacenamiento | Marco, medidor y categorías reales de la SD; explorador accesible | Comparar transiciones y validar en consola |
| Actividad | Cinco pestañas sobre el historial, cola y ofertas reales; volver conserva la pestaña al abrir un detalle | Filtros por tipo, animaciones y comprobación en consola |
| Ajustes | Marco, cinco paletas y acabados persistentes, visibilidad e indicadores del notch | Comparar acabados, audio, accesos de mando y movimiento en consola |

## LAN entre Wii U y Windows
La Wii U cliente recoge una solicitud de medición del enlace verificado y devuelve el resultado con su mismo identificador.
El emisor y el receptor no deben tratar temporizadores visuales como resultados medidos.
Comprobar: Wii U→PC, PC→Wii U, desconexión durante la prueba, reintentar, prueba en serie y retorno de pulso.
Pruebas automáticas locales no establecen paridad visual o comportamiento real de hardware.

## Medidas verificadas en el HTML local aprobado

Viewport de 854 × 480, medición DOM sin alterar el prototipo original. Se tomó cada
pantalla después de que terminara su transición. Son referencias para comparar el
dibujo nativo; no son capturas de la aplicación en la consola.

| Elemento | Rectángulo (x, y, ancho, alto) |
|---|---|
| Navegación | 14, 79, 142, 349 |
| Área de página | 167, 79, 673, 349 |
| Portada | 167, 79, 673, 139 |
| Notch plegado | 72, 0, 710, 49 |
| Botones del notch | 705, 8, 32, 32 y 741, 8, 32, 32 |
| Notch abierto sin actividad | 72, 49, 710, 120 |
| Notch con dos transferencias en vista simple | 72, 49, 710, 202 |
| Mapa LAN | 167, 164.3, 673, 196.7 |
| Consola en LAN | 442.9, 218.6, 121.2, 88 |
| Primera tarjeta de Guardados | 170, 161.3, 144, 194.7 |
| Primera miniatura de Galería | 167, 164.3, 220.3, 113.8 |
| Primera tarjeta de Ajustes | 167, 142, 333, 65 |


## Revisión después de ver las capturas de consola

- Retiradas las franjas superior e inferior y el logotipo de la cabecera; queda solo el notch sobre el contenido.
- Selección lateral por toque o pulsación del stick izquierdo (también ZL + izquierda). Cruceta/stick arriba y abajo, A para entrar, B o derecha para volver al contenido. Ajustes navega por la cuadrícula visible.
- Guardados y Cuentas comparten geometría, con tarjetas mayores y medio debajo del nombre. Buscar mantiene su propio acceso; favorito usa estrella y ya no se ofrece fijar juegos. En acciones quedaron L/R a los lados, copia en SD, LAN y subida a Nube.
- El fondo decorativo se compone una vez por paleta. Se eliminó la presentación de fotogramas sin cambios en reposo; no es equivalente a medir los FPS de una interacción real.
- Glifos antialias y texto largo con puntos suspensivos en vez de reducir la fuente. TV conserva filtrado lineal durante transiciones y GamePad usa muestreo nativo. Full HD sigue emitiendo un lienzo lógico de 854 × 480 ampliado, no dibujo nativo de toda la interfaz a 1920 × 1080.
- Pendiente medir rendimiento interactivo, revisar contraste/nitidez en TV y contrastar el notch (plegado, expandido, equipos y avisos) contra el HTML en la consola. El 9 FPS informado corresponde a la compilación anterior.


## Segunda revisión de interfaz y lectura de SD

- Menú lateral con ZR en pantallas principales, notch con menos; los iconos del menú usan el color de texto del tema. Controles de pie recolocados cerca del borde inferior sin tocar el borde.
- Galería distingue vacíos de imágenes y vídeos. Desde la primera fila, arriba lleva el foco a los filtros. La transición entre filtros estira el contenido entrante sin mover el menú lateral.
- Almacenamiento mide bajo demanda con Y o Analizar SD: capacidad y espacio libre del volumen, más las carpetas de CreamCloud. Otros datos se calcula por diferencia. El análisis no modifica los archivos y no afirma recuperar espacio.
- El fondo de las opciones del juego usa desenfoque separable por píxel, se guarda cuando se abre el menú y no se vuelve a generar al recorrer juegos. L/R cambia la tarjeta sin desplazar las acciones.
- En el render acelerado, abrir/cerrar el notch recorta entre texturas ya preparadas; la composición no repite la escena CPU por fotograma. Todavía requiere medir tiempos reales y cotejar el aspecto con el prototipo en consola.


## Salida local de compilaciones Wii U

- Entregar cada compilación Wii U validada en cremacloud-wiiu/build/, reemplazando los binarios homónimos (Cream_Cloud.wuhb, cremacloud_wiiu.rpx y cremacloud_wiiu.elf). El paquete normal conserva el nombre Cream_Cloud.wuhb.
- Si se solicita una variante experimental, usar una subcarpeta de build/ para no confundirla con el paquete normal. No publicar ni modificar la SD por este paso.


## Notch, conexiones y Nube

- Notch plegado: LAN a la izquierda, barras sin milisegundos, nombre individual o resumen de equipos según el espacio; direcciones y progreso en paneles propios.
- Pruebas LAN: tiempo visual independiente de la respuesta real; las cifras manuales miden el ping HTTP, no toda la verificación. La vista en vivo reutiliza el chequeo de pares salientes verificados; los entrantes sin medición conservan su estado de presencia.
- Ajustes de conexiones: permisos por dispositivo consultables, bloqueo persistente para revelar IP y prueba manual de Internet. La prueba usa HTTPS de Cloudflare y muestras sintéticas de 2 MiB de bajada y 512 KiB de subida, sin enviar nombre de red, datos de la app ni archivos. Los límites de Wii U afectan la medición; no es una certificación de la velocidad contratada.
- Nube muestra hora de creación de Drive en UTC y origen declarado en los metadatos. Mover un archivo o carpeta seleccionados a la papelera requiere confirmación. Nunca borra la carpeta padre implícitamente.
- Android/PC: las cuentas ZIP verificadas por LAN se registran como respaldos, sin publicarlas en la galería ni restaurarlas por defecto. La prueba automática usa una cuenta sintética. No sustituye probar con dos equipos reales.

## Resultados locales y consulta sin Internet

- Almacenamiento conserva en la SD el último análisis completo, con fecha, capacidad, espacio libre y desglose. Y vuelve a medir; una lectura incompleta o cancelada no elimina el análisis anterior. El valor guardado no equivale al espacio libre actual.
- Ajustes → Configuración de conexiones → Velocidad de Internet: el perfil actual muestra su última medición disponible. L/R o las flechas permiten recorrer hasta 12 redes con su fecha, latencia, descarga y subida. El historial funciona sin Internet; medir de nuevo requiere red y solo empieza tras pulsar el botón.
- La asociación usa el perfil configurado de Wii U, el tipo de interfaz, el SSID para Wi-Fi y los parámetros de ruta disponibles, no la IP asignada a la consola. No se guardan nombres de red, direcciones ni contraseñas en el historial. Wii U no proporciona en esta API una identidad inequívoca para routers con la misma configuración; no es un inventario de puntos de acceso. Las pruebas sin una identidad utilizable o que cambian de conexión no se guardan.
- Estos archivos de configuración no se muestran en el explorador de CreamCloud. El modo local y el historial no crean una réplica de Drive ni de la biblioteca remota. Pendiente comprobar la persistencia de la SD y NetConf en consola física.


### LAN, Nube y descanso
- Host Windows / cliente Wii U: la lectura de solicitudes en el estado no depende del orden de las propiedades JSON. La prueba asistida conserva el enlace verificado. Los pulsos LAN del mapa y el notch se dibujan sobre la escena ya renderizada; el sonido del resultado se dispara al mostrarlo, no al recibir la respuesta.
- Nube: detalles separados de alta, origen, modificacion y ultima actualizacion de CreamCloud. Los paquetes nuevos usan un TXT interno `.creamcloud-meta-v1.txt` marcado como `cc_meta_v1`; las plataformas actualizadas lo omiten del explorador y de los archivos restaurados. Drive conserva sus propios permisos: que CreamCloud lo oculte no impide verlo en Drive. El metadato que no existe en respaldos anteriores aparece como no registrado.
- El reemplazo de un slot en carpeta prepara un respaldo aparte y solo manda el anterior a la papelera tras publicar la copia completa. Si falla la confirmacion de la papelera, no se borra la copia nueva. Un duplicado se conserva para revision en lugar de arriesgar las dos copias.
- Mantener + durante tres segundos activa el descanso en la Wii U. Es un modo dentro de la aplicacion con notch y avisos; no sustituye un servicio del sistema ni promete seguir si la consola suspende la aplicacion.
- Validacion pendiente en hardware: repetir LAN desde ambos extremos y comprobar fluidez y audio; usar una carpeta y slot de prueba para verificar la subida Wii U, actualizacion desde Android o Windows y descarga cruzada. No usar una partida unica para estrenar el flujo de reemplazo.

### Descanso y reproducción
- La taza de Inicio abre Descanso al mantener + o tocarla durante tres segundos. En Descanso la misma taza se vacía para volver. El cambio de escena ocurre detrás del líquido; los 49 fotogramas del borde y el audio de 900 ms están preparados como recursos. El tema colorea el líquido. Se conserva la preferencia de reducir movimiento.
- Durante el descanso, X pausa o reanuda la música de fondo y L/R cambian de pista. El notch y los avisos conservan sus controles. El descanso no es una suspensión de la aplicación de Wii U.
- La carátula musical proviene de la etiqueta local si el archivo la trae. Sin carátula, el medidor usa muestras reales de audio. No hace peticiones externas para obtener una imagen.
- El ahorro del GamePad es para la pantalla; no apaga la consola. La prueba de batería, tiempo de vídeo/sonido y respuesta al despertar queda para hardware real.

## GamePad en modo descanso

- En Descanso, toca el ojo arriba a la derecha o pulsa Y. Al terminar el cierre y soltar los controles, solo la LCD del GamePad entra en standby con `VPADSetLcdMode(VPAD_LCD_STANDBY)`. La TV, las notificaciones y las tareas de CreamCloud siguen activas. Pulsa un botón para despertar la pantalla; esa primera pulsación no ejecuta otra acción. La aplicación restablece el modo de pantalla al pasar a HOME o salir.
- Cuando hay superficies separadas para TV y GamePad, el cierre y la apertura se dibujan sobre el GamePad. La salida 480p compartida anima solo el ojo antes de dormir la LCD para no ocultar la TV ni duplicar el renderizado.
- La interfaz usa [la API VPAD documentada por WUT](https://github.com/devkitPro/wut/blob/master/include/vpad/input.h). El temporizado, cancelación y desbloqueo tienen una prueba portátil; todavía hay que validar la llamada y el comportamiento físico en una Wii U.

## Modo claro y oscuro

- Ajustes → Apariencia permite elegir Claro u Oscuro sin cambiar la paleta o el acabado Sólido/Frutiger Aero. Los siete conjuntos tienen ambas variantes. La preferencia se recuerda en la SD; una configuración anterior conserva sus valores y abre en Claro.
- Las superficies de teclado, tarjetas activas, conexiones y avisos usan el color adecuado para el modo. Los esqueletos de carga toman sus tonos de la paleta elegida en ambos renderizadores, y quedan estáticos con Reducir movimiento.
- La comprobación portátil cubre contraste de los tonos de texto principales y secundarios, las 28 combinaciones y la lectura de configuración anterior. Falta revisar apariencia física en TV y GamePad.

### Controles de Nube y Descanso
- En Nube, izquierda/derecha cambia de columna (Ubicaciones, Archivos, Detalles); arriba/abajo elige ubicación o archivo dentro de la columna. A abre carpetas; ZR abre o cierra los detalles. Terminar una descarga no sustituye la pantalla de Nube por Recibidos.
- En Descanso, A silencia solo la música (sin perder la posición ni silenciar efectos), X pausa/reanuda, L/R cambia de pista y ZR activa o desactiva la repetición de una pista. Sin repetición la pista se detiene al terminar; volver a reproducir empieza desde el inicio.

## Controles del GamePad

- Ajustes → Controles permite mostrar insignias de Wii U, Xbox o PS4 y activar o desactivar el táctil dentro de CreamCloud. Si el táctil se desactiva, sigue siendo posible volver a activarlo con la cruceta y A.
- Wii U y táctil activado son los valores para instalaciones existentes sin preferencias guardadas. Elegir iconos no cambia el mapeo de los botones ni agrega compatibilidad con mandos externos.

### Controles, gestos y formatos de música
- Ajustes > Controles guarda los iconos de Wii U (por defecto), Xbox o PS4 y el uso del táctil. Los iconos solo cambian las pistas visuales; no cambia el mapeo físico ni añade mandos compatibles. Con el táctil apagado, un toque nuevo avisa durante dos segundos, sin activar acciones. El mando permite reactivar el táctil.
- La taza de Descanso, el aviso del lápiz y los efectos de toque, arrastre y pulsación sostenida se dibujan en la misma capa global. La taza no está duplicada por pantallas. Conserva las protecciones de entrada en confirmaciones y otros flujos que no deben interrumpirse.
- Agregar desde SD admite MP3 y WAV PCM; convierte localmente FLAC, AAC, M4A con AAC, .opus y Ogg con Vorbis u Opus. La conversión se puede cancelar, no modifica el original y preserva carátulas compatibles. Límites de conversión: 128 MiB de entrada y 20 minutos de salida.

### Multimedia, notch y refresco en reposo
- El aviso de táctil apagado conserva los dos segundos y aparece arriba a la derecha como un icono sin texto. Los gestos usan un rastro que se desvanece y un aro de pulsación.
- Equipos del notch separa acciones del equipo y de la sesión LAN. Cruceta derecha entra a las acciones, arriba vuelve a la lista y A activa. Apagar el servidor pide confirmación.
- Recibidos ajusta el lienzo al abrir imágenes grandes. El vídeo prepara los fotogramas antes de su hora de presentación y actualiza una textura aparte en las pantallas sin superposiciones; OSScreen conserva el repintado compatible.
- Sin actividad, el renderizador presenta un fotograma en caché aproximadamente cada segundo sin repintar la escena. La lectura de PapayaHUD y la fluidez audiovisual quedan pendientes en consola.

### Descanso y paneles
- La taza conserva el llenado como indicador al mantener +. Añade acabado de cerámica y una tecla inferior redondeada sin texto, con iconos acordes al mando seleccionado.
- Descanso rota doce consejos, datos y chistes. Los consejos de controles muestran su insignia. La música y los paneles de Nube tienen secciones y estados visualmente diferenciados.
- Ajustes > Apariencia alterna entre el carrusel original y la cuadrícula de seis columnas por dos filas en Guardados. Se guarda la preferencia sin cambiar el catálogo; búsqueda, favoritos y acciones conservan su comportamiento.

### Accesos y controles en GamePad
- El consejo de Descanso va encima del reproductor. Anterior, reproducir/pausar y siguiente usan solo iconos y las insignias del mando.
- La taza y el aviso temporal de táctil apagado ocupan espacios simétricos de 44 × 44 en los extremos superiores. El aviso sigue siendo global, sin texto y solo al tocar con el táctil desactivado.
- La vista completa asigna izquierda/derecha de la cruceta a saltos de 10 s; L/R aún cambia de archivo. El fondo y la barra siguen la paleta y la salida de vídeo apunta a 30 Hz en GPU; la tasa real de imágenes distintas depende del archivo y de la consola.
- Ajustes > Apariencia > Vista de Guardados permite recorrer 18 juegos de ejemplo en ambas distribuciones. A aplica; B vuelve sin cambiar la vista en uso.
- En Nube, tocar Cuentas o elegirla con la cruceta funciona aunque el servicio esté ocupado. La búsqueda es de solo lectura; se eliminó el acceso duplicado sin texto.

### Biblioteca musical, multimedia y gestos
- La Galería y la tira de navegación cargan miniaturas de vídeo buscando un fotograma alrededor de 1 s en segundo plano. Los vídeos cortos o difíciles de leer recurren al primer fotograma disponible o a un icono. La obra incrustada de audio se lee localmente cuando el formato la admite.
- El visor muestra nombre, formato, tamaño, controles y detalles por separado. Se quitó el refresco manual de Galería. Inicio usa el logo sin fondo, sin cambiar el icono del menú de Wii U.
- Los efectos táctiles usan una estela corta con desvanecimiento, un toque con borde suave y un pulso de salida al soltar una pulsación sostenida. Tras estabilizarse no fuerzan repintados continuos.

### Biblioteca compartida de música
- Ajustes > Sonido y vibración > Biblioteca incluye Coffee Time y las pistas copiadas desde SD. La pista elegida es la misma en Sonido y Descanso. X abre la confirmación para retirar una pista. Coffee Time se oculta mediante una preferencia; borrar una pista importada retira solo la copia interna y conserva el original. Si no hay pistas, se desactivan los controles de música, no los efectos ni la vibración.
- Las carátulas JPEG/PNG se leen de los metadatos locales cuando existen. Se aceptan carátulas ID3 de MP3 y WAV, bloques FLAC, cover de M4A y metadatos de Ogg Vorbis/Opus. Si no hay carátula se usa el indicador visual existente. No se buscan imágenes en la red.

### Navegación multimedia y bibliotecas
- El audio admite pantalla completa con carátula, espectro y controles. La taza responde en el visor aunque se encuentre a pantalla completa; Descanso suspende el archivo reproducido y conserva el contexto de la galería. Se mantienen las protecciones de los cuadros de confirmación.
- Los deslizamientos horizontales recorren Galería, las fotos y los juegos; los deslizamientos verticales avanzan por filas de las cuadrículas. Se respetan los bordes al tocar, no se activa la tarjeta cuando termina un arrastre y los cambios de página tienen transiciones sin distorsionar el texto. En Descanso silenciar y repetir muestran iconos y botones del mando.
- El decodificador por software adapta el trabajo según el retraso: escalado más ligero, sin ampliar archivos pequeños innecesariamente, y vuelve a más calidad al estabilizarse. Los controles indican cuando baja temporalmente de calidad. La cadencia real aún requiere medición en consola.
- Configuración de conexiones separa estado LAN real, privacidad por equipo y rendimiento. Las pruebas de Internet distinguen datos medidos de mediciones guardadas.

### Estabilidad de Galería
- Fuera de Galería y durante la reproducción, se suspenden las lecturas del catálogo y la generación de miniaturas. Los resultados y la selección se conservan; al volver se completa lo pendiente. La cuadrícula solicita solo miniaturas; abrir la imagen solicita su vista de mayor resolución.
- El catálogo retiene los 512 archivos más recientes con un heap acotado, sin recorrer los 512 por cada archivo adicional. Un fallo al crear el worker se reintenta como máximo tres veces, con espera y estado de error legible. No se cambia ningún archivo de usuario.

### Wii Remote

- El primer mando Wii Remote detectado conserva el puntero y sus controles hasta desconectarse (perder la barra sensora no cambia de mando).
- El puntero es una mano con máscara suavizada a 2×, se recolorea con la paleta activa y se compone sobre la escena sin reconstruir la interfaz.
- A selecciona donde apunta (o la selección de cruceta si se usa sin IR), B vuelve, + abre navegación lateral, − abre el notch, 1 equivale a X y 2 a Y. La cruceta mantiene las acciones de dirección.
- Encender/apagar la pantalla del GamePad y entrar/salir de descanso conservan sus restricciones físicas. El Wiimote no puede despertar el GamePad.
### Puntero Wii Remote (revisión)

La mano utiliza las rutas vectoriales ComicHandArt de [QuietPointer](https://github.com/quietapps/QuietPointer), con licencia MIT. CreamCloud rasteriza un atlas a 2× con antialias y adapta el tinte del tema; la punta es el hotspot. La estela limitada, el pulso de clic y el anillo de mantener pulsado se componen sobre la escena, sin reconstruir los elementos UI. El modo de movimiento reducido evita la animación. Licencia y SVG fuente se conservan en licenses/ y la licencia también acompaña el WUHB.

## Análisis manual de la SD

- Almacenamiento → Analizar SD muestra la fase real y las entradas revisadas, no un porcentaje estimado. Y o el botón Cancelar detienen el recorrido entre llamadas de lectura; si ya se está guardando un resultado completo, se termina ese guardado.
- Mientras se mide, siguen visibles las cifras del último análisis. Cancelar o no poder completar la lectura no reemplaza esas cifras. Actualizar el explorador solo relee la carpeta actual y no dispara un análisis completo.
- El recorrido y la lectura/escritura de sus resultados guardados se hacen en un hilo de baja prioridad, con pausas breves para no monopolizar la SD. No vuelve a recorrer la carpeta de cuentas dentro de Datos de CreamCloud. Pendiente comprobar en hardware la fluidez bajo carga y con música activa.

## Copias del sistema y navegación de la NAND

- **Almacenamiento → Copias de seguridad del sistema** consulta los nombres y tamaños de copias conocidas en la raíz de la SD o en carpetas de respaldo admitidas. No lee su contenido, no detecta ni expone archivos de claves y no verifica que una imagen sea completa o restaurable. Las convenciones de nombres incluyen las del [Wii U NAND Dumper](https://github.com/wiiu-env/wiiu-nanddumper-payload).
- Los paquetes guardados de la aplicación se muestran aparte, con su ruta y tamaño. **Versiones de CreamCloud** solo abre Actualizaciones; los controles y las confirmaciones del actualizador no cambian. Un paquete de CreamCloud no es una copia del sistema.
- **Explorar NAND** lista únicamente títulos MLC accesibles mediante el cliente de archivos normal de Wii U. Se pueden recorrer los identificadores de título y sus carpetas admitidas de contenido y metadatos; nunca se abren archivos, ni se muestran partidas, cuentas, claves u otras áreas sensibles. No monta volúmenes ni modifica los permisos o la consola. Si no se puede acceder a un volumen, se informa de que no está disponible.
- Ambas vistas leen metadatos en segundo plano con límites de entradas y navegación por botones, pantalla táctil y puntero. No crean, borran, transfieren ni restauran copias.
