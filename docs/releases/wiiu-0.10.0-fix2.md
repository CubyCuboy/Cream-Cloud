# CreamCloud Wii U 0.10.0 Fix 2

## Contenido nuevo

- Modo Concentración: pulsación prolongada para elevar los elementos con distintas acciones y presentar sus controles contextuales, con fondo difuminado; las eliminaciones siguen requiriendo confirmación.
- Aviso «Ahora suena» al cambiar de pista fuera de Descanso. Se abre como reproductor centrado, con carátula disponible, controles, volumen y avance cuando la duración es conocida.
- Gestión de energía de los mandos desde Ajustes de controles, atajo L3 + R3 y opción de activar el emisor infrarrojo del GamePad al detectar un Wiimote compatible.
- Archivos online: selección explícita de alcance y confirmación antes de exportar a SD. La preparación para compartir es opcional y manual; no envía credenciales automáticamente por LAN ni Nube.

## Correcciones

- Actualizador: acepta revisiones positivas; se usa Fix 2 por compatibilidad con el lector ya instalado de 0.10.0 (Fix 1 fue una compilación interna no publicada).

- Scroll vertical y horizontal: navegación continua con cruceta, agarre táctil y Wiimote, límites de recorte, vistas previas de Guardados y Asistente. La combinación A + B no debe activar retroceso durante el arrastre.
- Transiciones entre pantallas y juegos: composición de fotogramas coherente y protección de contenido durante cambios rápidos de dirección y carga de imágenes.
- Asistente CreamCloud: el puntero y el táctil activan el elemento seleccionado en lugar de la opción anterior.
- Altavoz Wiimote: continuidad de la muestra durante la edición del volumen y sincronización de comandos asíncronos; el nivel se aplica sin reiniciar continuamente la muestra. Requiere prueba audible en hardware.
- Nube: diagnóstico de papelera por fase, estado HTTP y motivo conocido; respuesta centrada, prevalidación correcta según tipo de elemento y transporte que evita mutaciones no confirmadas. La causa concreta del HTTP 403 sigue pendiente de captura en consola.
- Fotos de Google y Mii: uso de la resolución disponible, proporciones preservadas y paneles de detalle sin solapamiento.

## Retoques

- Rockola: barra más amplia, controles y scroll separados, portada o icono, identificación de pistas del sistema, modos Orden, Mezcla y Manual más claros, y controles de avance y volumen arrastrables.
- Efectos: fundido de la música al entrar y salir, selector por acción, iconos y pruebas en Concentración.
- Apariencia: títulos más nítidos, contraste de patrones de café y estrellas, respuesta al puntero diferenciada por estilo y sin pixelado involuntario.
- Menú retráctil: unión interior sin borde/sombra interna, versión instalada bajo Ajustes, icono de configuración del notch y reloj con contorno Retro.
- Notch adherido al borde superior, con extremos simétricos; taza de Descanso ampliada y anillo centrado.
- Nube: comparación vertical de zonas horarias con formato de reloj elegido, etiquetas más amplias y contadores contenidos.

Versión exclusiva de Wii U. Las pruebas automatizadas no sustituyen la comprobación física en consola de rendimiento, Wiimote, emisor infrarrojo y la papelera de Drive.
