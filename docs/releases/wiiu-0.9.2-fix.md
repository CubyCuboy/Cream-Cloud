# CreamCloud Wii U 0.9.2 Fix

Seguimiento de 0.9.1, tras comprobar la actualización OTA en hardware. Este paquete sólo actualiza Wii U; Android y Windows conservan su canal 1.0.2.

## Nuevos contenidos
- Pantalla terminal de salida al menú de Wii U en TV y GamePad: informa del cierre de tareas y la finalización de la instalación, sin porcentajes inventados.
- Pestañas laterales y del notch integradas con sus respectivos controles ZL y ZR.

## Bugs y correcciones
- Se corrige el bloqueo del desplazamiento de Equipos al alternar táctil, puntero y cruceta.
- Pestaña accesible en notch simple y extendido; mejora de la detección de toque y arrastre.
- Adaptación de Actividad y del espacio disponible en ventana de navegación lateral oculta.
- Cadencia interactiva durante scroll táctil y Wiimote; retorno a ahorro en reposo.
- Reproductor: margen de preroll y cola de imágenes aumentados; reducción de descarte por jitter y de invalidación redundante de caché al convertir NV12. La cadencia en la consola sigue pendiente de medición física.
- Indicador de jugador 1 y poses de puntero normal y de agarre del pack redistribuible Wii Homebrew Cursors de drmr, con efectos de tema.

## Retoques a elementos actuales
- Rockola con indicador del desplazamiento interno; controles de Conexiones y detalle de Guardados redistribuidos en la vista ancha.
- Las acciones de notificaciones de conexión muestran la prueba y su resultado dentro del propio diálogo.
- Asistente de instalación renovado con botones amplios y textos completos, también en inglés.
- Apariencia: opciones agrupadas, desplazables y paletas más visibles.
- Se conserva la actualización transaccional y recuperación; la 0.9.1 permanece disponible. Los recursos de terceros conservan sus créditos y licencias.

## Alcance de verificación
Compilación PowerPC y empaquetado WUHB correctos. Pasaron 117 suites automatizadas, incluidas pruebas de navegación, transferencia, actualización, localización, renderizado y reproducción FFmpeg en PC. Los 30 FPS estables, la ergonomía del asistente y el tacto requieren la comprobación física en Wii U.
