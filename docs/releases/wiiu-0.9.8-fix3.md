# CreamCloud Wii U 0.9.8 Fix 3

## Nuevos contenidos
- Consola Debug reconstruida: sesiones Actual/Anterior, filtros por categoría, seguimiento en vivo, selección de registros, orden y desplazamiento continuo; exportación revisada antes de enviar.
- La simulación del notch permite cerrar todas las conexiones LAN simuladas con el mismo flujo de confirmación de la consola, sin tocar conexiones reales.

- Icono diferenciado de paquete de cuentas y partidas, con elección explícita de solo cuentas sin partidas en el selector múltiple.

## Errores y correcciones
- Se corrige la indicación de apertura/cierre normal del notch (botón menos); ZR queda reservado para más/menos detalles.
- La animación del cajón del notch utiliza una escena retenida y empieza tras la preparación de los fotogramas, no durante el renderizado inicial.
- Se corrige la transición de entrada a Nube para presentar el contenido como una escena completa y no como piezas separadas.

- La foto Mii de nuevas copias conserva hasta 96 píxeles reales por lado mediante un retrato opcional compatible con el registro anterior; copias ya existentes mantienen su resolución original con filtrado mejorado. Si Drive no acepta la extensión se conserva la copia clásica.

## Retoques a elementos actuales
- Scroll: se mejora la cadencia visual, la interpolación y el manejo de los gestos sin eliminar el agarre directo.
- Estilos: diferenciación de materiales, superficies, contornos y relieves. Sombras suaves en botones y más firmes en paneles grandes, adaptadas al tema.

Se conserva la reproducción multimedia y el flujo de guardados/transferencias. Esta revisión no modifica las versiones Android ni Windows. Se conserva la publicación anterior para recuperación.

Las licencias y créditos de recursos externos existentes se conservan; los archivos de licencia FFmpeg y el material de relink corresponden a esta revisión.
