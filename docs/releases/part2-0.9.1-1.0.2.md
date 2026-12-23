# CreamCloud — Wii U 0.9.1 Beta / Android y Windows 1.0.2 Beta

## Nuevos contenidos
- Ajustes: asistente inicial de idioma, apariencia, privacidad, configuración de conexiones y vinculación opcional de Google Drive, con resumen, persistencia del avance y transición de bienvenida. Se puede reabrir desde Ajustes; las actualizaciones conservan las preferencias.
- Actualizaciones: búsqueda automática configurable, aviso de nueva versión con notas y opciones de actualizar, recordar más tarde, omitir esta versión o desactivar el aviso; búsqueda manual siempre disponible. Diagnóstico de última búsqueda y resultado. En Wii U se conserva una copia recuperable del WUHB previo y se registra el arranque verificado. Android y Windows validan el paquete antes de ofrecer el instalador del sistema.
- Historial independiente de Actividad, con registros de envío y recepción, hora, origen, destino y duración. Limpieza de historial sin eliminar archivos. Reanudación negociada de transferencias y prevención de duplicados.
- Debug: sesión actual y anterior, detalles/filtros de eventos y errores, exportación explícita a LAN y nube, carpetas por fecha, rotación y protección de datos sensibles.
- Menú lateral ocultable (clásico predeterminado), navegación ampliada, muescas del Notch y simulaciones de envíos/descargas pausables. Respuesta visual y sonora opcional al apuntar a controles con Wiimote.
- Biblioteca de música del sistema: Saucer Lane (Sheetwise Studio), Puzzle Loops (yema7582) y Lobby Time (Kevin MacLeod, CC BY 4.0). La edición pública utiliza Morning Pour (CC0) como pista inicial. Coffee Time se conserva en la compilación privada: autor/licencia pendientes de identificar, no se redistribuye en esta edición.
- Tres bancos de efectos seleccionables: Qvantor, DAEDAL y NSFRL (CC0), además del original. Altavoz Wiimote opcional, apagado por defecto; volumen independiente. Sección de agradecimientos y licencias en toda la plataforma.
- Windows: opciones separadas de acceso directo al escritorio y al menú Inicio en el instalador, conservando la identidad de actualización.

## Bugs y correcciones
- Actualizador Wii U: destino de instalación exacto, evita duplicar icono, verifica y prepara descarga junto al archivo activo, conserva respaldo, revierte errores de sustitución y restaura el cierre ProcUI. Estado final bloquea controles excepto retorno al menú. No se arranca la consola automáticamente.
- Vídeo: corrige ritmo de presentación, cola y orden temporal; procesamiento paralelo de conversión, evita repintar controles ocultos, y métricas separadas de decodificación/conversión/cola/presentación. HOME pausa audio y vuelve a sincronizar el vídeo. La fluidez final depende de la prueba física.
- Notificaciones: selección y borrado por ID, resolución de solicitudes/fallos, resultados de transferencia coordinados entre ambos dispositivos sin sincronizar avisos privados.
- Solicitudes LAN: espera de consentimiento sin caducar mientras el enlace está activo, tolerancia a fallos transitorios y calidad de conexión medida por latencia, no RSSI inventado. Reanudaciones conservan progreso confirmado y no reenvían automáticamente operaciones inciertas.
- Cuentas ZIP: clasificación por contenido y metadatos, actualización de Recibidos/Cuentas, nombre y Mii importables a perfil local seleccionado, no se clonan credenciales ni identidad en línea; paquetes completos conservados para manejo manual. Wii U comprueba volumen, cuenta, partida base y espacio antes de restaurar; respaldo verificado y recuperación transaccional.
- Guardados: paginación y desplazamiento según el ancho efectivo, tanto en vista clásica como ampliada. Ajustes del scroll táctil y puntero Wiimote.

## Retoques
- Tarjetas de Actividad con IP oculta, contadores alineados, tiempos claros; iconos y badges mejor proporcionados.
- Animaciones LAN y nube diferenciadas por dirección, transición del menú, contenedores Inicio, estado de búsqueda en tarjeta Wii U, muescas del Notch.
- Puntero cerrado Homebrew (drmr, dominio público, atribuido) y nueva respuesta al apuntar; icono de Wiimote en Descanso. Animación de restauración SD↔Wii U con iconos de archivos y confirmación de las fases reales.
- Actualizador con diseño renovado, progreso y velocidad reales, notas y sonidos de hitos discretos.

## Transparencia de pruebas
Compilaciones de prueba y suites automatizadas no sustituyen pruebas físicas de Wii U, Wiimote, restauración real ni actualización OTA. Windows abre el instalador únicamente si verifica un publicador Authenticode válido; un MSI sin firma se descarga/verifica pero no se ejecuta automáticamente. Android exige identidad y firma compatibles. Los créditos y licencias de cada recurso se incluyen en el código y paquetes.

Validación de la compilación pública: 113/113 suites nativas (112 en la pasada y la suite de audio repetida exitosamente después de incluir su PCM redistribuible), 148/148 pruebas JVM, APK release firmado con el mismo certificado que la beta anterior y MSI generado/verificado con dos opciones de accesos directos. Se reprodujo exactamente el RPX mediante los objetos de relink LGPL. No se ejecutó en hardware ni se instaló el MSI.
