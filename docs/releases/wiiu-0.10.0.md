# CreamCloud Wii U 0.10.0 Beta

## Contenido nuevo

- Ajustes de apariencia: interruptores con desplazamiento elástico y opción de movimiento reducido; etiquetas visibles de fondos y patrones en español e inglés. Los patrones del pie conservan una altura máxima del 16 % y mayor contraste adaptado a cada paleta.
- Personalización de efectos: ajustes por acción, selección de banco y previsualización. Mejoras de los controles y de la reproducción independiente de la Rockola y Descanso.
- Actividad: historial ampliado con dirección de transferencias, origen LAN o Nube, equipos identificados y filtro de errores. Detalles de conexión por dispositivo con tiempo conectado, latencia y calidad cuando hayan sido medidas.
- Actualizador: comprobación automática durante periodos de inactividad (30 segundos por comprobación), catálogo de versiones verificadas (incluidos los Fix) y aviso de versión disponible con opciones de actualización, aplazamiento u omisión. Las comprobaciones respetan la configuración de avisos y se pausan durante operaciones incompatibles.

- Descanso: indicador de carga dentro de la batería, controles de reproducción secuencial, aleatoria o manual en la barra y desconexión voluntaria de mandos compatibles. El sistema puede desconectar un Wii Remote mediante su API, no garantiza el apagado físico.
- Galería y Archivos: marcos proporcionados e iconos según el tipo de archivo, conservando los decodificadores existentes.

## Errores y correcciones

- Navegación LAN: foco y accesos de mando corregidos en las acciones de servidor, IP manual y prueba de dispositivos; Probar todos no inicia una búsqueda incidental.
- Actividad: navegación y disponibilidad de acciones ligadas a los registros reales; persistencia de la información sobre cada transferencia y su dispositivo.
- Controles de interfaz: recorte interior por la forma exacta del contenedor; el texto, los iconos y las muestras no invaden el borde ni las sombras exteriores durante el desplazamiento.
- Altavoz del Wii Remote: continuidad del flujo ADPCM, control de volumen y coordinación de avisos entre mando y TV. La mejora está comprobada en pruebas de codificación y gestión de eventos; la reproducción audible requiere validación en una consola.
- Actualizador: manejo de fallos de red, espera progresiva y caché condicional de consultas públicas; no realiza instalación automática en Wii U.
- Nube: cálculo de tamaños por metadatos, sumas recursivas acotadas y estados parciales; fechas de subida y modificación según consola, zona regional o desfase UTC elegidos. La papelera de Drive mantiene el diagnóstico por fase y permiso; un fallo HTTP 403 requiere confirmar la causa en hardware con la cuenta vinculada.

## Retoques de elementos actuales

- Estilos de foco y selección diferenciados: Aero con reflejo de vidrio, Sólido con contorno suave firme y Retro con escalones deliberados. Texto e iconos mantienen su antialiasing.
- Sombras de Aero con cobertura subpíxel de mayor resolución; se conserva la dirección inferior e izquierda y su intensidad por material y tamaño. Retro conserva la sombra dura y escalonada. El patrón de tarjeta se limita al pie y no oculta el texto.
- Pestaña ZL con sombra y forma acorde al estilo; márgenes simétricos en el menú retráctil.
- Ajustes y asistente comparten los componentes de interruptores, vistas previas y selección de apariencia.
- Se mantienen los caminos de reproducción de vídeo existentes.

Esta versión es exclusiva de Wii U. Android y Windows cuentan con una publicación independiente. Las validaciones automatizadas y el empaquetado comprueban las rutas de código y la integridad de los archivos; quedan pendientes las pruebas físicas de rendimiento, altavoz Wii Remote, mandos y Drive en una consola real.
