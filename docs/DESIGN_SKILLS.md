# Design Skills aplicadas — CremaCloud

Este documento recoge las referencias de diseño revisadas (de los posts indicados por el
usuario) y cómo se aplicaron a la app (Android y Windows, código compartido en `shared`).

## Referencias consultadas
- **ThinkUI** — https://thinkui.xyz (guía de UI para agentes IA)
- **Anti UI Slop / Uizze** — https://uizze.com (evitar estética genérica de IA)
- **Taste Skill** — https://github.com/Leonxlnx/taste
- **Emil Design Engineering** — https://github.com/emilkowalski
- **Vercel Web Design Guidelines** — https://github.com/vercel-labs
- **Impeccable** — https://impeccable.style
- **Material 3 Expressive** — sistema base para animaciones/loaders
  (referente: https://github.com/edenkollcinaku/ExpressiveUI, SwiftUI)
- **Microinteracciones de UI** (Tab Bar, Toast, Skeleton, Swipe Actions) — aplicación con Claude/Codex

## Principios aplicados en el código
1. **Estado único y claro** — el header muestra un solo indicador de conexión
   (Conectado Cable USB / Local LAN) con rol (Eres cliente/host) y última conexión;
   sin redundancia de píldoras duplicadas.
2. **Jerarquía visual** — tarjetas con esquinas redondeadas, superficies por tono
   (`primaryContainer`, `secondaryContainer`, `tertiaryContainer`, `surfaceVariant`)
   y texto con jerarquía tipográfica M3.
3. **Microinteracciones** — animaciones de entrada (fade + expand) en tarjetas de
   transferencia, `animateContentSize()`, spinner/barra de progreso durante subidas,
   overlay de prueba automática centrado (sin solaparse con la barra del sistema).
4. **Adaptabilidad** — scroll en pantallas de contenido (Configuración, Enviar/Recibir),
   `FlowRow` para chips/etiquetas evitando recortes, `safeContentPadding()` y
   `navigationBarsPadding()`.
5. **Claridad de roles/transporte** — iconos de dispositivo (Android/PC/Wii U),
   insignias de transporte (USB/LAN) y origen (cliente/servidor) en cada archivo.
6. **Flujos con confirmación** — consentimiento (global popup y por descarga) para
   recibir archivos: Aceptar este / Aceptar todos / Rechazar, y política configurable
   ("Preguntar siempre" / "Aceptar siempre").

## Pendiente / siguiente iteración
- Aplicar por completo la identidad Material 3 Expressive (loaders con formas animadas,
  barras de progreso ondulantes, toggles expressivos).
- Hacer que la notificación de escritorio (Windows) permita aceptar/rechazar desde la
  propia notificación.
- Unificar el resto de pantallas con el mismo tratamiento visual (transiciones entre
  pantallas, estados vacíos ilustrados).
