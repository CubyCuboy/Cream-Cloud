# Rediseño de CreamCloud para Android y Windows

- [ ] Inicio ilustrado y navegación contextual
- [ ] Biblioteca, perfiles y búsqueda. Búsqueda añadida por nombre, ID y código.
- [ ] Notch, avisos, animaciones y preferencias
- [ ] Topología LAN y USB con privacidad por equipo
- [ ] Explorador Drive adaptable
- [ ] Ajustes, temas, privacidad, almacenamiento y sonidos
- [ ] Carátulas inteligentes, filtros y galería
- [ ] Comparación visual con el prototipo interactivo y pruebas en ambos clientes

El conector de Figma devolvió el límite de llamadas Starter al pedir el contexto y la captura del nodo 36:3. La búsqueda se deriva del alcance escrito y queda pendiente de revisión visual.

- Carátulas: selección persistente al recorrer alternativas en la galería, descarga de la visible o de las seleccionadas y vista parcial de vecinas. Validación visual pendiente.
- Ajustes → Emuladores abre la configuración existente.
- Primera apertura y Wii U fuera de alcance.

- Notch: Avisos y Desplegar tienen controles separados de 48 dp y 8 dp entre ellos. El contador de transferencias se mantiene en el panel si falta ancho arriba. Pendiente comprobar en dispositivo.
- Carátulas: paginación ajustada a lotes de 30.

- LAN: IP oculta por equipo, mostrar y copiar, ocultación IPv4 y IPv6 con corchetes en mensajes de la pantalla y sin dirección LAN en notch. Pendiente nodo radial PC y revisión USB.
- Drive: tres columnas en Windows amplio, atajos comprobados con el listado raíz y espacio inferior Android. Pendiente validación visual.
- Ajustes: Carátulas inteligentes y Sobre nosotros con sus cuatro apartados. Pendiente Sonidos, preferencias del notch y privacidad global.

- Inicio: Biblioteca, Conexión de dispositivos y Nube en la misma secuencia en Android y PC, con tarjetas aprobadas y acceso a Transferencias.
- Carátulas: la detección del emulador añade sus identificadores a la cola inteligente existente, con control de caché. Pendiente validación visual y en hardware.

- Notch: preferencias persistentes de visibilidad y despliegue. El control de despliegue se bloquea cuando está oculto y Avisos queda disponible con contador. Pendientes variantes, rotación y motion avanzado.

- Notch: rotación de actividad y porcentaje cuando el origen ofrece progreso, fijación de actividad sin afectar la transferencia y marquesina solo al fijar. Falta validar anchuras y variantes de presentación.

## Port directo: primera apertura incluida por Cuby
La exclusión anterior de primera apertura quedó revocada; Wii U sigue fuera.
- Asistente compartido de seis pasos, carpeta real con SAF en Android y Documentos o carpeta elegida en Windows, estilos reutilizados, controles guardados, notch compartido con guía, detección existente, revisión editable y transición de café.
- Compilaron Android y Windows. Pasaron las dos pruebas de navegación del asistente. No se instaló.
- Falta verificación visual y en hardware, permisos reales de CARPETA/SAF y reinicio de instalación limpia, inventario simultáneo Cemu/Fractal con fichas completas, playback y licencia de audio y las demás diferencias del checklist. No marcar la migración completa.

## Continuación directa
- Inventario Cemu/Fractal consulta ambas instalaciones sin alterar el emulador activo. Ajustes y primera apertura reutilizan tarjetas, con ruta autorizada, juegos con partida y cuentas. Seleccionar carpeta es por emulador, sin abrir registros de credenciales para el inventario. Primer pase compilado en Android/PC.
- Sonidos: preferencia persistente, efecto de bienvenida y biblioteca de archivos elegidos localmente. Android usa el selector del sistema; PC reproduce WAV/AIFF/AU PCM. La música comienza apagada y no se distribuye la pista de Wii U sin confirmar licencia. Compilación aprobada en la primera tanda; la reproducción real sigue por validar.
- Notch comparte preferencias de contenido en Ajustes y primera apertura: USB, LAN, contadores, actividad y campana. Queda validación visual/diferencias de comportamiento.
- Mapa LAN radial para Windows ancho y diagrama de cable USB añadido al código; se conserva la lógica existente de prueba de enlaces y el modo avanzado. Pendiente validar el último build y el flujo físico. No se instaló.

## Verificación y puntos pendientes
- La búsqueda LAN ya permanece en la misma pantalla del mapa, sin sondear equipos no verificados. Aparecen al descubrirse y se vinculan por acción expresa del usuario. Windows ancho muestra un mapa radial y Android conserva cables por fila con privacidad de IP. La topología no se ha probado en una red con hardware físico.
- El tutorial nativo reutiliza el notch y resalta la flecha, contadores, chincheta, equipo y campana; Revisión permite saltar a un paso y regresar. Queda comparar el acabado visual con Figma.
- APK de depuración y distribuidor Windows generados; suite JVM de 58 pruebas aprobada en la tanda previa y nueva compilación completa aprobada. Se lanzó una comprobación incremental posterior a la preferencia de agrupación de equipos (normal/individual).
- Pendientes de paridad funcional/visual: reglas persistentes de recepción por dispositivo con identidad fiable; detalle y animaciones avanzadas del notch; revisión visual Inicio/Biblioteca/Drive/carátulas; comprobación de permisos SAF, audio y descubrimiento USB/LAN en hardware. La pista de Wii U no se quedó incluida. No instalar ni modificar Wii U.
- Confirmada la revisión posterior a la agrupación: se generaron el APK de depuración y la distribución Windows; 58 pruebas JVM aprobadas.
- El notch nativo suma el pie de detalles en Equipos y Transferencias, desplazamiento dentro del panel y filtros de Descargas y Envíos. Solo muestra rutas o destinos conocidos; no infiere señal ni tasa de transferencia. Validación visual y de comportamiento en dispositivo pendiente.
- Windows busca Documentos en la ubicación del sistema (también cuando se redirige) antes de usar la ruta por defecto del perfil.
- Mapa LAN compacto: dos columnas cuando hay espacio y una en ventanas más estrechas. Cada ramal queda en el borde exterior de su propia tarjeta y el fallo se dibuja solo ahí. Falta verificar en el dispositivo.
- Tanda del mapa compacto, el detalle y filtros del notch y Documentos del sistema: Android y Windows empaquetados y JVM aprobada. Segunda revisión de la caché de carátulas mantiene la previsualización disponible cuando no hay carpeta de caché.
- Cuby autorizó al cierre actualizar solo su Nubia por ADB inalámbrico. No desinstalar ni borrar datos, no actualizar otro dispositivo y no instalar en Windows. Si Nubia no está disponible al terminar, pedirle activar la depuración inalámbrica.

## Revisión posterior a la prueba en Nubia
- El corte anterior quedó instalado por ADB inalámbrico, conservando los datos. Se cotejó el APK instalado con el binario local y eran idénticos. No se cambió la etiqueta 0.7 Beta.
- Referencia verificada: prototipo interactivo, capa de código 36:3. El conector no devolvió el diseño por el límite del plan; se comprobó la vista interactiva en el navegador.
- Notch: Descargas, Envíos y Equipos como pestañas principales, movimiento entre ellas, Avisos solo en la campana visible en ambos estados. La cola usa las transferencias de la app; no inventa actividad ni métricas.
- LAN: controles, rol y mapa en un panel, tarjeta central y corredores separados en Android; radial, tarjetas compartidas y control de IP individual en PC. Se prueba únicamente un destino habilitado por la conexión real. Los ejemplos simulados de Figma no se trasladan como dispositivos conectados.
- Validar la nueva revisión compilada y el aspecto en el dispositivo antes de afirmar que coincide con Figma. Para cada revisión realmente lista y probada, Cuby autorizó actualizar solo su Nubia por ADB inalámbrico sin borrar datos.

### Pulido de notch y LAN tras probar la revisión
- Texto claro/oscuro del notch calculado por luminancia sobre el fondo renderizado; las tarjetas usan su propio color de texto. Prueba de contraste para fondos claros, oscuros e intermedios.
- Retirado el acceso redundante Envíos y recibidos de las colas (el historial sigue en su pantalla). Estados vacíos para Envíos, Descargas, Equipos y Avisos; el aviso abierto conserva su historial y estados de lectura.
- LAN Android con controles compactos, menos márgenes laterales y separación superior; el mapa gana ancho y una luz de fondo radial. Iconos de los equipos toman el color de la tarjeta.
- IP oculta por defecto para instalaciones nuevas y existentes; el ojo muestra/oculta una tarjeta sin cambiar el ajuste global. Configuración puede mostrar todas explícitamente. El icono Copiar aparece solo cuando la IP está visible. No se cambiaron transporte ni permisos de LAN.

### Afinado de LAN y gesto del notch
- Se compararon directamente en el prototipo los estados de búsqueda, cliente/servidor, conexión manual y Avisos. LAN ahora tiene título y Volver antes de una tarjeta compartida. En Android, iniciar/detener y buscar comparten la primera fila; Conectar por IP ocupa todo el ancho de la segunda. En PC las tres acciones se agrupan en una fila.
- El modal manual usa el diseño de la referencia y valida IPv4 y puerto sin iniciar redes ni simular conexiones. Búsqueda real con entrada/salida animada, indicador, cierre y cancelación. Rol toma el estado real del servidor y no se finge un servidor de muestra.
- El notch tiene tirador y gesto ascendente/descendente en la cabecera, sin capturar el scroll de su panel. El detalle usa borde punteado e icono de expansión. Avisos incorpora tarjetas con icono, estados y marcado reversible.
- Pendiente confirmar en el hardware las animaciones con dispositivos LAN conectados; los estados del prototipo no son una prueba de red real.

### Detalle de actividad adaptativo
- Ver más/menos detalles sigue visible y el contenido anima su altura natural con tope y desplazamiento interno. No se reserva la altura máxima para una sola tarjeta.
- Las fichas muestran nombre, origen, destino, enlace, estado, tasa media medida y porcentaje cuando se conoce el tamaño. El progreso sale del flujo de bytes de archivos locales/USB y de Drive; los lotes de Drive sin tamaño y enlaces sin medida se rotulan sin inventar datos. El 100 % de bytes no equivale por sí solo a una confirmación del receptor.
- Separación adicional antes del título, sombra del notch y control Volver con contorno e iconografía propia. Se añadieron pruebas del muestreo, estimación y ausencia de tamaño.

### Conexión de dispositivos, USB y avisos sin ruido
- El notch recorre cerrado, abierto y detalles con gestos por pasos. Sin contenido desplegable en la pestaña no aparece el botón punteado; el modo compacto conserva las píldoras LAN y USB sin texto de actividad vacío.
- Buscar y no encontrar equipos no produce un aviso. Los fallos contra pares detectados se conservan, con detalles, marcado reversible, eliminación individual y confirmación para borrar el historial.
- Menú Conexión de dispositivos y mapa USB revisados en el prototipo interactivo. LAN/USB tienen tarjetas con iconos de CreamCloud, selección/rutas y conteos reales. USB muestra el equipo local y los pares conectados o detectados, excluye ADB inalámbrico de la lista física y conserva los controles avanzados existentes. No se agregaron dispositivos simulados ni se modificó Wii U.

### Notch por actividad y tarjetas de conexión por tema
- El notch abierto muestra «Sin actividad por ahora» solo cuando no hay secciones con contenido. Descargas, Envíos y Equipos aparecen según actividad y conexiones visibles. Si desaparece la pestaña seleccionada, se abre la primera disponible.
- En compacto, las píldoras de LAN y USB aparecen solo con una conexión confirmada; se conserva Avisos como entrada independiente.
- Conexión de dispositivos tiene más separación bajo el notch. Las tarjetas de LAN y USB adoptan la paleta y el estilo Sólido o Frutiger Aero, y el dibujo USB muestra un cable de datos con dos conectores distintos.

### Inicio del prototipo y notch persistente
- Inicio usa las etiquetas, acciones y tres ilustraciones originales del prototipo: Conexión de dispositivos, Nube y Biblioteca. Android las apila; el escritorio usa una cuadrícula adaptable.
- Navegación del prototipo: Inicio, Biblioteca, LAN y Ajustes en Android; en Windows se agrega Nube en el lateral. Los accesos apuntan a funciones reales, incluida la entrada directa a Drive desde Nube.
- El notch activo se monta fuera de las transiciones de página: la navegación no reinicia apertura, pestaña ni pin. Se mantiene el ejemplo de Primera apertura separado de la actividad real.
- USB usa exactamente los mismos colores de tema que LAN en el selector; no cambia el comportamiento de ninguna conexión.

### Ajustes, contraste y navegación de LAN
- Ajustes se organiza como el prototipo: Experiencia, Privacidad y recepción, y Almacenamiento y proyecto, con sus controles en rutas separadas. Dispositivo y Google Drive conservan sus herramientas en un bloque adicional. Apariencia ya no duplica el interruptor de privacidad.
- Notch tiene bloques de comportamiento e indicadores; el brillo de la campana no cambia los avisos. Sonidos incluye volumen general real y biblioteca aparte; no se empaquetó música sin una pista disponible para la aplicación.
- Sobre nosotros incluye secciones desplegables y enlace/QR locales del repositorio. No se agregaron permisos ni excepciones automáticas por equipo al flujo de recepción existente.
- Los iconos de navegación, encabezado e Inicio toman un color legible del tema. Las pantallas mantienen su propio margen dentro de la transición; LAN usa fundido y el notch conserva su estado global.

### Audio original de Wii U, recepción y emuladores
- Coffee Time usa la pista PCM estéreo original de CreamCloud para Wii U (24 kHz), empaquetada en WAV sin transcodificación con pérdida. Está en Biblioteca de música y es la opción inicial si se activa la música; no sustituye una pista del usuario. Conserva el volumen general y de música; la pista incluida mantiene la ganancia relativa de Wii U.
- Los efectos provienen de las muestras MIT incluidas con CreamCloud Wii U; se conservan texto de licencia y ajustes de volumen. Hay botones de prueba y efectos al navegar. No se modificó la versión de consola.
- Archivos recibidos separa la regla activa, carpeta e historial y confirma antes de limpiar el historial. No se borran las descargas.
- Emuladores muestra solo instalaciones o carpetas de partidas reconocidas. Android usa el icono de la aplicación cuando está instalado; en escritorio se usa el icono del ejecutable de Cemu si está disponible. Se mantienen Buscar de nuevo y la selección manual de carpeta de Cemu en Windows.

### Carátulas, inventario de almacenamiento y Biblioteca
- Catálogo y descargas ofrecen Wii U, Wii y Nintendo 3DS. Se conserva la compatibilidad con los archivos DS anteriores: no se muestran en la galería, ni se borran, y si existen se contabilizan en almacenamiento.
- Caché y almacenamiento separa preferencias (tema, modo, audio y notch), vinculación de Google Drive sin credenciales visibles, y carátulas por plataforma. El total de imágenes no duplica una variante activa; iconos y vistas previas se cuentan por separado. Limpiar vistas previas no borra descargas ni sesiones.
- Dispositivo pasa a identidad y modo de interfaz. Se elimina el selector obsoleto de pantalla de inicio; los nuevos arranques abren Inicio.
- Las secciones internas de Ajustes animan su cambio y conservan su estado de navegación. Biblioteca añade un acceso a Carátulas que regresa a Biblioteca; ambas tienen navegación y cabeceras de colección renovadas.

### Un solo encabezado y barra configurable
- La misma cabecera temática unifica Inicio, Biblioteca, Ajustes, Carátulas y las pantallas de conexión. Biblioteca conserva solo el título, su subtítulo y el acceso directo a Carátulas, sin las dos tarjetas intermedias.
- Conexiones en la navegación abre el selector de LAN y USB en ambas plataformas.
- Ajustes permite añadir, quitar, reordenar y ocultar la barra. El orden se guarda en el dispositivo; al ocultarla no se borra. Restablecer recupera los valores predeterminados de la plataforma. Los accesos fijos de recuperación a Inicio y Ajustes aparecen solo cuando hacen falta, incluso si el notch está desactivado.

### Transferencias, barra adaptable y primer inicio
- Transferencias se abre desde Inicio, desde el pie de LAN y USB, y desde la barra si se añade ese acceso. Los enlaces de LAN y USB quedan fuera del mapa y sirven incluso sin un equipo conectado, para consultar el historial.
- La pantalla separa el estado de conexión y las acciones de Recibidos, Enviados y Pendientes. Conserva importación, gestión de archivos y operaciones existentes; no inicia envíos al abrirse.
- La barra móvil mide el ancho, el número de accesos y la escala de texto. Con pocos accesos los centra, con más reparte el ancho, y cuando no caben evita reducir demasiado los botones usando desplazamiento lateral.
- El asistente conserva los seis pasos, permisos y carpeta elegida. Se renovaron la cabecera y el indicador de progreso, las transiciones y la revisión sin borrar preferencias de instalaciones existentes.

### Conteos y tarjetas de Transferencias
- Recibidos, Enviados y Pendientes muestran el total en una insignia aparte del nombre de la pestaña.
- El filtro Cuentas reconoce los respaldos que figuran en el catálogo local de cuentas. No deduce tipos por el nombre del archivo ni mezcla cuentas con partidas.
- Las tarjetas reservan el encabezado para identificación y estado. Abrir, o aceptar y descargar, queda destacado en el pie. Quitar del historial y eliminar copia local se conservan como acciones separadas; no se cambiaron confirmaciones ni transferencias de red.

### Apariencia y notch compartido

- El tema se actualiza sin montar otra copia de la pantalla. Ajustes muestra una vista previa local hasta salir de Apariencia; el asistente guarda la selección en Revisión.
- La chincheta va en la fila de la transferencia, junto al nombre y al progreso. Ambos flujos usan el mismo notch; el asistente lo alimenta con un ejemplo y la app usa los datos disponibles de la transferencia real.
- Equipos muestra barras de calidad y permite probar el enlace ya verificado sin cambiar la configuración de red. Las rutas de ejemplo del asistente son simuladas y no conectan equipos reales.
- Sonido permite previsualizar Coffee Time y un efecto de Wii U antes de guardar el asistente, con sus volúmenes independientes.
