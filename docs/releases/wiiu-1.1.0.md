# CreamCloud Wii U 1.1.0

## Contenido nuevo
- Catálogo común de actualizaciones para Wii U, Android y Windows, con metadatos firmados digitalmente, historial de versiones y verificación de descargas.
- Centro de ayuda independiente en Ajustes, con veinte guías bilingües, 147 pasos, buscador y explicaciones detalladas de Google Drive, OAuth JSON, respaldos, restauración, cuentas, transferencias y solución de problemas.
- 44 consejos y chistes nuevos para Descanso: 122 tarjetas bilingües en total.

## Errores y correcciones
- El actualizador deja de consultar directamente la API REST de GitHub durante las comprobaciones habituales. Caché validada, espera ante límites del servidor y protección contra catálogos antiguos.
- Rockola prepara la siguiente pista de duración conocida aproximadamente 12 segundos antes del final. Precarga del decodificador, metadatos y carátula real, con cancelación cuando cambia la selección o el orden de reproducción.
- Apertura del audio y consulta de metadatos más eficientes; el reproductor evita convertir carátulas redundantes durante la preparación.
- La portada de la pista actual se comparte entre reproductores y la notificación. Un indicador animado de puntos muestra la carga real cuando hace falta, sin sustituir la portada por otra incorrecta.

## Retoques de elementos actuales
- Animación reversible de entrada y salida de Rockola, respetando el modo de movimiento reducido.
- Pantalla de apoyo a CreamCloud rediseñada, con QR y enlace directo a Ko-fi.
- Conserva las mejoras de apariencia, guardados, control, restauración, NAND de solo lectura y multimedia publicadas en Fix 4.
