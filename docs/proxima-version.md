# CreamCloud · Próxima versión

Punto de partida: Wii U 0.9.6 Fix y Android/Windows 1.0.5 Beta. Las ideas de esta lista quedan guardadas para la próxima versión. Las prioridades indican el orden propuesto de trabajo.

## Primera tanda propuesta

- [x] **Continuar transferencias desde Actividad.** Reutilizar la reanudación existente desde el historial y la ficha de transferencia. Mostrar el último progreso confirmado, el origen y qué falta para continuar. La acción solo debe aparecer cuando la transferencia sea recuperable.
- [x] **Vista previa antes de restaurar.** Mostrar juego, cuenta, destino, fecha y tamaño de ambas partidas, y dónde quedará el respaldo. Reutilizar la misma confirmación desde SD, LAN y Google Drive.
- [x] **Búsqueda y filtros en Guardados.** Buscar por juego o cuenta. Filtrar por ubicación y fecha. Reutilizar las tarjetas actuales y conservar la posición al volver del detalle.
- [ ] **Medir la fluidez en Wii U.** Medir el menú retráctil, el puntero y la galería en consola. Repetir los recorridos después de cada ajuste para comprobar el efecto sobre el tiempo por fotograma.

## Otras mejoras propuestas

- [x] **Comparar copias de una partida (archivadas localmente).** Reunir copias de SD, LAN y Drive en la ficha del juego. Mostrar fechas, tamaños y diferencias verificadas. Permitir abrir la vista previa de restauración desde la copia elegida.
- [x] **Ver el historial de respaldos por juego y cuenta.** Consultarlo desde Guardados y recuperar una generación anterior disponible. Usar el mismo historial de respaldos y el mismo flujo de restauración.
- [x] **Filtrar Actividad por dispositivo y estado.** Encontrar envíos, recepciones e incidencias sin recorrer el historial entero. Compartir filtros y estados entre la lista y el detalle.
- [x] **Comprobar una conexión LAN desde la ficha del dispositivo.** Mostrar si responde, cuándo se vio por última vez y si hay una transferencia pendiente. Respetar la preferencia de IP oculta y reutilizar la comprobación de conexión.
- [x] **Mostrar avisos accionables en Nube.** Indicar si se requiere volver a vincular la cuenta, reintentar una operación o esperar una conexión. Reutilizar el estado de la operación al abrir su ficha.
- [x] **Facilitar el manejo de Galería con mando.** Mantener el foco y la posición al volver de una foto o un vídeo y recuperar el filtro activo. Aplicar la misma lógica en Galería, Capturas y Recibidos donde compartan navegación.
- [x] **Revisar el espacio recuperable en la SD.** Mostrar cuánto ocupan las miniaturas y otros archivos regenerables. Antes de limpiar, indicar los elementos afectados y utilizar el flujo de limpieza existente.
- [ ] **Mejorar la legibilidad en GamePad y TV.** Revisar texto pequeño, contraste y foco visible en temas claro y oscuro. Ajustar los estilos compartidos para que la corrección alcance todas las pantallas que los usan.

## Validaciones que vienen de la versión anterior

- [ ] Verificar el reinicio después de actualizar con Aroma en una Wii U física.
- [ ] Probar la importación de Mii y cuentas contra instalaciones reales de emuladores compatibles en Android y Windows, incluida la selección de cuenta predeterminada y la conservación de partidas.
- [x] Ejecutar la prueba de descarga en vivo de GameTDB con conexión. (Verificada en la suite JVM.)

## Feedback de la prueba de Wii U

### Primer avance en código

- [x] El arrastre del Wiimote requiere A+B en listas desplazables y en la pestaña lateral. A conserva la selección y la pulsación prolongada.
- [x] GamePad y mandos con botones de hombro avanzan y retroceden en el asistente con R y L. El Wiimote conserva el acceso con la cruceta.
- [x] Las pantallas principales se desplazan verticalmente según el orden del menú lateral. En modo de movimiento reducido se conserva el cambio inmediato.
- [x] El notch usa el desenfoque compartido, oscurece más el fondo al extenderse y oculta la pestaña lateral. El botón de extender tiene un acabado e indicador rediseñados y «Probar todas las conexiones» usa el acabado azul.

Estos cambios forman una compilación de prueba separada. Las comprobaciones en consola siguen pendientes.

### Archivos online y restauración de partidas

- [x] **Corregir el flujo de archivos online y separar respaldos de identidad.** Reproducir el caso reportado en el que la app funciona pero los archivos online no se aplican. Seguir el recorrido desde la descarga y preparación hasta la escritura en la cuenta destino. Confirmar el resultado leyendo lo aplicado, y explicar el error si alguna fase falla.
- [x] **Exportación local online y extracción de partidas portables.** Ofrecer una acción explícita para extraer los archivos compatibles, elegir la cuenta que los va a usar y aplicarlos mediante el flujo compartido. Mostrar preparación, progreso, resultado y errores. Verificar qué formatos admiten el cambio de cuenta y que el contenido aparezca realmente en el destino elegido.
- [x] **Animar y sonorizar la restauración de partidas en Wii U.** Representar preparación, verificación, aplicación y progreso real con animaciones y sonidos. Reutilizar los iconos de SD y Wii U que ya tiene CreamCloud y el mismo componente de progreso en las distintas rutas de restauración.
- [x] **Resolver el final de la restauración.** Mostrar una animación de éxito o fallo. Si falla, presentar el motivo y permitir reintentar, conservando el juego y el destino seleccionados. Si tiene éxito, volver a Guardados con el juego abierto y su menú contextual disponible para repetir la operación.

### Navegación y controles

- [x] **Transiciones entre pantallas.** Usar Android y PC como referencia de ritmo y comportamiento para Wii U. Al navegar desde el menú lateral, elegir una transición vertical según el orden de las opciones. Los ejemplos pedidos son Inicio → Ajustes hacia abajo y Ajustes → Actividad hacia arriba. Resolver la dirección en un solo lugar y reutilizar la misma transición entre pantallas.
- [x] **Arrastre con Wiimote.** Activar el arrastre únicamente con A y B pulsados a la vez. A por sí solo debe seguir seleccionando. Probar ambos órdenes de pulsación y la liberación de cualquiera de los dos botones.
- [x] **Abrir la taza con Wiimote.** Usar la combinación de + y − y mostrar ese atajo en el botón o pista únicamente cuando el mando activo sea un Wiimote.
- [x] **Pasos del asistente.** Usar L para retroceder y R para avanzar en GamePad y otros mandos con esos botones. Actualizar las pistas de la interfaz y comprobar los límites del primer y último paso.

### Notch, descanso y apariencia

- [x] **Notch normal y extendido.** Difuminar el fondo al abrirlo normalmente y oscurecerlo más al extenderlo. Mantener oculta la pestaña del menú lateral mientras el notch esté abierto. Animar la apertura, el cambio entre normal y extendido, y el cierre desde cualquiera de los dos estados.
- [x] **Control de extensión del notch.** Rediseñar el icono y el acabado visual del botón de extender, con estados de foco y un indicador claro de la acción inversa al estar extendido.
- [x] **Taza de Descanso.** Sustituir el diseño actual de la taza por el del logo de CreamCloud y reutilizar ese recurso.
- [x] **Apariencia por secciones.** Separar y espaciar las categorías. Dar a cada grupo un encabezado y un límite visual claro. Propuesta de grupos para validar al diseñar: estética y tema, modo claro u oscuro, disposición y efectos visuales.
- [x] **Prueba de conexiones.** Cambiar el botón «Probar todas las conexiones» a azul mediante el estilo compartido del botón. Revisar contraste y foco en las tres estéticas.

### Sonidos en todos los bancos

Cada banco debe cubrir estos eventos mediante el mismo mapa de sonidos. Comprobar la respuesta con los mandos compatibles y las opciones de volumen y silencio existentes.

| Grupo | Eventos solicitados |
| --- | --- |
| Desplazamiento | Arriba, abajo, izquierda y derecha. |
| Notch | Abrir normal, extender, cerrar directamente desde extendido, contraer a normal y cerrar desde normal. |
| Puntero Wiimote | Pasar sobre botones y contenedores, con un sonido distinguible de seleccionar con A. |
| Notificaciones | Normal, error, pendiente, eliminar y marcar como leída. |
| Conexión | Cambios de estado en el notch y en LAN. |
| Restauración de partidas | Preparación, verificación, aplicación, progreso y resultado de éxito o fallo. |

### Música del sistema y Rockola

- [x] **Repetición y fundido.** Hacer que las canciones del sistema completen al menos tres vueltas en la reproducción automática con repetición activa. Aplicar un fundido al final de la última vuelta y pasar a la siguiente pista. Permitir quitar el loop manualmente.
- [x] **Música independiente de la Rockola.** Mantener la reproducción y la posición de la pista en un controlador compartido. Al entrar en Descanso, desactivar la Rockola de Sonido y dejar activa solo la de Descanso, continuando la misma pista sin cortes. Permitir cambiar de tema musical y quitar el loop en Descanso. Al salir, devolver el control a la Rockola de Sonido conservando la pista, su posición y el estado que dejó el usuario.

## Criterio de implementación

Cuando varias pantallas necesiten la misma lógica o el mismo elemento visual, deben llamar a una función o componente compartido. Pasar como parámetros el texto, tamaño, datos o estado que cambian. Si ya existe una implementación que cubre el caso, ampliarla y reutilizarla. Verificar las funciones existentes desde sus rutas habituales, incluidas las que usan respaldos y preferencias de versiones anteriores.

## Dirección visual de Wii U

- **Frutiger Aero**, estética principal. Superficies claras o tintadas, profundidad suave, brillos localizados, reflejos discretos e iconos definidos. Dar prioridad a contraste y foco visible en GamePad y TV.
- **Sólida**, variante existente. Superficies opacas y color continuo, con los mismos controles, posiciones y estados.
- **Esmalte**, tercera estética propuesta. Tarjetas opacas que recuerdan a cerámica esmaltada, con bordes iluminados y sombras cortas. Paleta base marfil, verde jade y azul cobalto, con modo oscuro grafito y acentos menta. Un degradado leve puede aportar volumen sin necesitar desenfoque del fondo.

Tema, modo claro u oscuro y estética deben mantenerse como opciones independientes. Dibujar las mismas tarjetas, botones, indicadores y focos mediante los componentes existentes. Resolver el acabado con valores compartidos de paleta, borde, sombra, opacidad y brillo. Las pantallas deben solicitar el componente y su estado al código compartido.

Probar primero las tres estéticas en Actividad, Guardados y el actualizador. Revisar tamaño de texto y foco con Wiimote, cruceta y toque, en GamePad y TV. Comparar el coste de pintar cada estilo en hardware antes de extenderlo.

Para preparar los diseños, usar Figma Generate Design y Figma Generate Library, disponibles en el complemento de Figma. Documentar las reglas de reutilización con Figma Create Design System Rules. Usar la skill Screenshot para revisar vistas y compararlas con las capturas de GamePad y TV que se obtengan en consola.

### Skills instaladas a partir del Short de Anton

- [Better Interface](https://github.com/jakubkrehel/skills) para revisar flujos, jerarquía, accesibilidad y acabado visual. Sus skills de apoyo permiten revisar cada aspecto por separado.
- [Interface Design](https://github.com/Dammyjay93/interface-design) para documentar los componentes y las reglas compartidas de las tres estéticas.
- [Baseline UI](https://github.com/ibelick/skills/tree/main/skills/baseline-ui) para revisar espaciado, tipografía y jerarquía.
- [Transitions.dev](https://github.com/Jakubantalik/transitions.dev/tree/main/skills/transitions-dev) e [Improve Animations](https://github.com/emilkowalski/skills) para revisar y diseñar transiciones. En Wii U, adaptar las referencias web al renderizador nativo y a la opción de movimiento reducido.


## Estado de la entrega 0.9.7 / 1.0.6

La revisión retomada del 23 de diciembre integra la entrega local 0.9.6/1.0.5, los retoques posteriores y las mejoras de la lista. Las nuevas funciones deben utilizar datos medidos, no estados ficticios. Límites que siguen siendo explícitos:

- La exportación de archivos online se mantiene local y comprueba la copia; no aplica OTP, SEEPROM, certificados ni credenciales de una cuenta a otra. Para partidas portables se usa restauración con elección de destino y respaldo.
- El historial compara metadatos de respaldos archivados o descargados, no contenido remoto que todavía no está disponible. El filtro por año en Guardados refleja la modificación de la carpeta de la cuenta.
- Android/Windows conserva el checkpoint de descarga verificado solo dentro de la sesión; no promete retomar una descarga después de reiniciar.
- La legibilidad, la fluidez de Wii U y el reinicio de Aroma requieren mediciones físicas; también la importación en emuladores reales. No se modificó el decodificador de video que ya se confirmó en consola.
- Frutiger Aero, Sólida y Esmalte se implementan con los componentes compartidos. La selección y persistencia están cubiertas por pruebas de host; falta valoración visual con GamePad y TV.
