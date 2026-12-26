# Comprobar el desplazamiento en una Wii U física

Usa una lista con más elementos de los que caben en pantalla. Arrastra durante unos tres segundos, suelta para dejar que continúe por inercia y repite la operación con el otro mando. No hacen falta transferencias ni operaciones de escritura para probarlo. Ajustes y la galería son dos buenos casos diferentes.

El registro local de sesión incluye líneas `scroll` desde el punto de presentación de la salida gráfica, no desde el muestreo del mando. No contienen nombres ni direcciones de equipos, cuentas o archivos.

- `scope`: 2 = equipos del notch; 3 = envíos/descargas del notch; 5 = Ajustes; 6 = Galería; 7 = Guardados; 8 = Cuentas.
- `input`: 1 = táctil; 2 = Wiimote; 0 = inercia tras soltar.
- `us`: ventana observada en microsegundos; `presented` incluye cambios del cursor, `moves` cuenta solo desplazamientos visibles distintos después de la primera muestra. Durante un arrastre continuo, `moves * 1000000 / us` estima los cambios de posición por segundo. Al quedarse quieto o frenar hasta menos de un píxel por frame, una cifra baja es normal.
- `retained`: frames cuyo fondo, menú y controles fijos se reutilizaron sin rehacer toda la pantalla. Cambiar de tema, recibir nuevos datos o abrir un modal requiere recomponer.
- `max-gap-us`: mayor intervalo entre presentaciones; `paint-us`, `upload-us`, `swap-us`: tiempo acumulado en rasterizado, subida de textura y presentación de las salidas. La salida se registra al volver de SDL, no mide el escaneo físico de la pantalla.

La prueba de escritorio verifica la política de 30 Hz y la reproducción exacta de píxeles; no prueba el rendimiento sostenido de una Wii U real.
