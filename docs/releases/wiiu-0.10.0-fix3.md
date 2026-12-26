# CreamCloud Wii U 0.10.0 Fix 3

## Contenido nuevo

- Notificaciones de versiones verificadas, con detalles, actualización y recordatorio posterior, sin duplicados. Comprobación automática en reposo y ajuste independiente para ocultar los avisos emergentes.
- Recuperación: posibilidad de seleccionar una versión anterior disponible en GitHub cuando falta el respaldo local, manteniendo la verificación y la confirmación de degradación.
- Nube: selector de slot para cuentas o partidas, notas opcionales y revisiones vinculadas al slot original. No se elimina la revisión anterior; los slots cuya compatibilidad no puede comprobarse solo permiten una copia nueva.
- LAN: consulta previa de coincidencias compatibles en los respaldos recibidos por el destinatario, limitada a la identidad del dispositivo vinculado. Permite revisar el resultado antes de crear una copia; no sobrescribe ni restaura partidas. Los receptores antiguos o no compatibles indican que no pudieron comprobarse. La implementación complementaria para Android y Windows queda preparada en el código compartido; esta publicación corresponde exclusivamente a Wii U.
- Nunchuk: controles C/Z y stick, combinación C+Z para Descanso, indicadores del mando y esquema de iconos elegido. Los mandos de tipo Pro se representan de acuerdo con Nintendo, Xbox o PlayStation sin alterar sus funciones.
- Intensidad independiente de fondos y patrones de tarjeta, y ajuste para ocultar Ahora suena sin detener la reproducción.

## Correcciones

- Composición de transiciones verticales y horizontales con fotogramas sincronizados. En el menú contextual se aíslan acciones e identidad del juego; en Galería el contenido central se anima sin trasladar barras y controles fijos.
- Scroll: coherencia entre foco, recorte y agarradera; mayor área útil de miniaturas; reducción de repintados y mejor respuesta al navegar con cruceta.
- Análisis de SD: animación y esqueletos de carga desacoplados del repintado de datos.
- Concentración: captura de la zona real al sostener táctil o Wiimote, comprobación de identidad, acciones y salida animadas, conservación de confirmaciones.
- Rockola: zona propia para scroll, iconos recortados en sus filas, botones con ancho según el idioma y selección vinculada a su geometría exacta.
- Altavoz Wiimote: muestra continua mientras se ajusta el volumen, ganancia en tiempo real y detención al soltar, con cero silencioso.
- Nube: cabeceras dentro de los bordes, contador singular, retratos de Mii proporcionados y nítidos cuando existe una fuente original verificable. El diagnóstico del HTTP 403 sigue pendiente de una prueba en consola.

## Retoques de interfaz

- Switches con estiramiento direccional, retraso en el extremo posterior y transición cromática en Aero, Sólido y Retro. Etiquetas y controles adaptados al idioma.
- Pestaña lateral fusionada sin borde interno al señalarla, menú clásico conectado a los bordes izquierdo e inferior, icono de Inicio suavizado y patrones restringidos al contenedor.
- Rockola: indicador de reproducción, favoritos diferenciados, orden compacto y textos sin etiquetas redundantes. Ahora suena: portada original, metadatos disponibles, controles y efecto Aero translúcido, con cierre B y estilo seleccionado.
- Descanso: barra de avance y volumen reorganizadas, texto más claro y vapor contrastado según la paleta, batería junto al mando.
- Mandos y energía: panel y confirmación ampliados, hitboxes ajustadas y opciones explícitas al dormir la pantalla GamePad.
- Biblioteca de música, Efectos, Archivos y Archivos online adaptados al margen retráctil, con mejor separación. Teclado con respuesta de escritura inmediata.

Las comprobaciones automatizadas no sustituyen una prueba física de fluidez, Wiimote, Nunchuk, infrarrojo, notificaciones y papelera en la consola. Android y Windows no se han actualizado mediante este paquete.
