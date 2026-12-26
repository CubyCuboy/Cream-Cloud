# CreamCloud Wii U 0.9.8 Fix 2

Corrección de la 0.9.8, sin pasar a 0.9.9. La publicación anterior y sus archivos permanecen intactos. El actualizador de 0.9.8 no distingue revisiones del mismo número: esta primera corrección se instala mediante descarga manual. Las futuras revisiones de la misma versión se reconocen con su número de Fix.

## Nuevos contenidos
- Recibo de exportación local en Archivos online con etapas reales, resultado y ubicación exacta del respaldo. La confirmación de éxito aparece al terminar la verificación y se mantiene hasta cerrarla.

## Bugs y correcciones
- Una sola barra visible e interactiva por área desplazable. La mano se ancla a la agarradera, el arrastre se limita al eje y la captura conserva el gesto A+B sin activaciones fantasma al liberar.
- Se eliminó el estado de exportación ambiguo: éxito, error y cancelación se distinguen y la copia nunca se da por lista antes de la verificación.
- Se recuperaron las sombras de los contenedores que se perdían al dibujar el scroll desde caché; se conserva la reproducción de video de la 0.9.8.

## Retoques
- Retro diferenciado con superficies mate, relieve de 6 px, acentos y paletas claras/oscuras. Sombras de 4 px perceptibles en el resto de estéticas.
- Controles redistribuidos en un único panel con divisiones internas por esquema, accesibilidad, pantalla táctil y Stylus, puntero y Wiimote; Movimiento reducido usa un interruptor.
- Sonido y vibración reorganizado en un panel continuo: reproductor, volumen, biblioteca, Rockola, efectos, avisos del Wiimote y vibración. Se conserva la lógica de reproducción de la 0.9.8.
- Patrón de configuración unificado: un panel por documento, divisiones internas, encabezados destacados y filas planas en Ajustes, Apariencia, Notch, Sonido, Controles, Conexiones/Internet, Idioma, Caché, Privacidad y Archivos online. Diagnóstico y recuperación conservan sus acciones y confirmaciones específicas. Se mantienen las vistas previas, los controles y la navegación clásica/retráctil.

No se modifican las versiones de Android/Windows. La prueba física de interacción, contraste y exportación queda pendiente en Wii U.