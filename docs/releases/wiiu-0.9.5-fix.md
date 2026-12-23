# CreamCloud Wii U 0.9.5 Fix

## Nuevos contenidos
- Diálogo de detección de actualización rediseñado, con mejor jerarquía de información y controles.
- Avisos de notificación priorizados en el altavoz del Wii Remote cuando está habilitado; conserva el volumen independiente.

## Bugs y correcciones
- Pestañas ZL/ZR más cómodas para el táctil y puntero, sin objetivos interactivos fantasma.
- Contornos de focus/hover según la geometría de teclado, botones y tarjetas; los controles que no tienen acción no generan un efecto de pulsación.
- Vídeo: búfer PCM con marcas temporales que desacopla la espera del audio del demultiplexor/decodificador, mantiene audio futuro y permite drenar mientras se programan imágenes. Scroll: reutilización del contenido fijo y actualización de filas/indicador, con plazos separados para el puntero y el desplazamiento. Telemetría de presión del audio, fotogramas, tiempos TV/DRC y presentación de scroll.

## Retoques
- Apariencia: paletas representadas con más claridad; resolución, vista de Guardados y reloj organizados en controles legibles.
- Flechas de apertura/cierre de las pestañas y feedback de puntero con el color del tema.

Validación: 123 pruebas nativas aprobadas (121 en la suite completa y dos fixtures actualizados reejecutados sin pérdida de cobertura), compilación PowerPC y reconstrucción del RPX idéntica.

Pendientes de verificación física: cadencia efectiva del vídeo y scroll, sonido del mando y aspecto de las nuevas pantallas.
