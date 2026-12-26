# CreamCloud Wii U 0.9.9 Fix 3

## Contenido nuevo
- Estética Retro con esquinas escalonadas, bordes nítidos y sombras duras orientadas hacia abajo y a la izquierda, en claro y oscuro. Solo Retro utiliza el tratamiento pixelado de las superficies; texto e iconos conservan su nitidez.
- Patrones decorativos configurables y con nombre, limitados al pie (16 %) de contenedores amplios: Ninguno, Granos tostados, Ondas suaves, Polvo estelar, Circuitos de café y Líneas de fósforo. Se conserva la selección de fondo independiente.
- Rockola y Sonido: orden de reproducción secuencial, mezclado o manual, independiente del bucle y compatible con estados de música separados o compartidos.
- Navegador de Archivos: apertura directa con puntero o pantalla táctil y carrusel del multimedia compatible de la carpeta actual, conservando la posición al regresar.

## Errores y correcciones
- El arrastre A+B del menú retráctil conserva la captura durante movimientos lentos, pausas y pérdidas breves de infrarrojo; decide la apertura al soltar.
- El volumen de avisos de Wii Remote usa el control de 0 a 100 % y espera la confirmación de inicialización del altavoz antes de enviar la muestra al mando, sin emitirla por TV y respetando volumen cero/silencio.
- Controles: márgenes simétricos, espacio entre filas y columnas y recorte del resaltado dentro de su área de desplazamiento.
- Se elimina el botón Actualizar de Archivos y su acción invisible; la lista se actualiza durante la navegación y al cambiar su contenido.

- Nube: solicitudes de papelera y renovación OAuth reforzadas, verificación de la respuesta y diagnóstico de etapa (sesión, permisos, traslado o verificación) y motivo seguro de HTTP 403. No se amplían permisos ni se realizan borrados permanentes. La causa exacta del 403 en la consola necesita la nueva prueba física.

## Retoques
- Sólido y Aero conservan sombras difuminadas bajo el contenedor y hacia su izquierda, atenuadas hacia arriba y adaptadas a la paleta.
- Vapor del indicador de taza limitado al estado lleno de Descanso.
- Actualizaciones: tarjeta de notas distribuida por ancho; se divide animadamente si hay una nueva versión, con L/R y equivalentes del Wii Remote 1/2. Búsqueda con animación continua ligada a las fases reales; selector inferior redistribuido.
- Galería: transición horizontal estable y reversible, placeholders de imagen, vídeo y música diferenciados y revelado suave de miniaturas.

Se mantienen las versiones anteriores y los caminos de reproducción de vídeo. Esta revisión es exclusiva de Wii U. La respuesta física del altavoz, del Wiimote y del rendimiento debe comprobarse en una consola.
