# CreamCloud Wii U 0.9.7 Fix

Incluye la entrega local 0.9.6 y sus correcciones posteriores.

## Nuevos contenidos
- Actualizador compartido desde Ajustes y el aviso de versión, con notas de la instalada y disponible, fases de descarga y verificación. Reinicio opcional si Aroma admite la operación; salida segura al menú como alternativa.
- Historial en Actividad con datos de cada transferencia, filtros por dispositivo/estado y continuación solo de operaciones con avance confirmado y recuperable.
- Guardados: búsqueda y filtros por cuenta, ubicación y año de modificación de la carpeta del usuario. Historial de respaldos locales con fechas, tamaños, origen y acceso a la restauración. Para comparar contenido remoto primero se descarga la copia correspondiente.
- Restauración unificada desde SD, LAN y Drive: vista previa de origen, destino, cuenta, espacio y respaldo, progreso real, resultado, reintento y retorno al juego. Exportación de partidas seleccionadas conservando el archivo original.
- Exportación online local en segundo plano, con copia y comprobación de lectura, progreso medido y cancelación. Los archivos de identidad y credenciales de consola permanecen en su respaldo local; no se trasplantan a otra cuenta.
- Perfil Google Drive con datos y gestión de cuenta; avisos accionables en Nube; detalles de dispositivo LAN con prueba de conexión, última respuesta y operaciones pendientes.
- Apariencia Esmalte junto a Sólida y Frutiger Aero, compatible con paletas y modos claro/oscuro. Debug con sesión actual/anterior y filtros.
- Análisis de SD con skeleton, espacio regenerable medido y limpieza con confirmación.

## Bugs y correcciones
- Wiimote: A selecciona y A+B arrastra; se corrige la gestión de pulsación, liberación y pérdida del puntero. El atajo +/− abre Descanso y solo aparece para el mando correspondiente.
- Se corrigen geometría y foco de botones, alineación del teclado IP, pestaña retráctil, menús, filtros y contadores. La opción de revelar IP desaparece cuando la privacidad la fuerza a permanecer oculta.
- La reproducción y las miniaturas conservan proporciones, estado y posición al volver a Galería; se mantienen capturas combinadas TV/GamePad.
- Formato de tamaños unificado en B, KB, MB y GB; velocidades derivadas de avance medido con unidades por segundo.
- Se preserva el decodificador de vídeo de la 0.9.5, cuya reproducción se comprobó en consola.
- Se conserva el respaldo y la comprobación del destino antes de restaurar; las operaciones online incompatibles muestran un mensaje en vez de modificar cuentas.

## Retoques a elementos existentes
- Transiciones verticales según el menú lateral; notch con desenfoque cacheado, oscurecimiento progresivo y pestaña oculta mientras está abierto.
- Estela continua y suavizada, foco y toques más visibles, icono de batería con rayo; menú retráctil integrado con borde punteado.
- Asistente/configuración con idioma y apariencia compartidos, pasos L/R en mandos compatibles y cruceta en Wiimote, secciones de controles y revisión.
- Galería con filtros, contadores, papelera de confirmación, portadas adaptadas y etiquetas TV/GamePad; títulos y márgenes adaptados al espacio disponible.
- Rockola y Sonido conservan la misma reproducción y posición al entrar y salir de Descanso. Las canciones del sistema completan tres vueltas con repetición y fundido antes de pasar a la siguiente; preferencias de loop y silencio persistentes.
- Sonidos en los cuatro bancos: direcciones de scroll, estados del notch, foco/selección, lectura/borrado de avisos, notificaciones, cambios de conexión y etapas de restauración. Taza de Descanso con el logo.
- «Probar todas las conexiones» con acabado azul, mejoras de apariencia y créditos.

## Verificación
- 130 comprobaciones de host correctas (incluidas las dos últimas pruebas de geometría y raster ampliadas a los tres materiales).
- La consola física sigue siendo necesaria para validar reinicio, fluidez y restauraciones reales. No se ejecutaron operaciones sobre partidas o cuentas reales.
