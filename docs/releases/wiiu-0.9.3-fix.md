# CreamCloud Wii U 0.9.3 Fix

Actualización de Wii U posterior a 0.9.2. Conserva el actualizador, los respaldos y el canal de Android/Windows 1.0.2.

## Nuevos contenidos
- Identidad de Google Drive en Nube, Ajustes y el asistente: nombre y foto de la cuenta vinculada, caché local verificada por cuenta, icono alternativo y descarte al desvincular. Se conserva el alcance drive.file.

## Bugs y correcciones
- Mayor resolución de portadas incrustadas en música, sin degradarlas prematuramente ni afectar la reproducción.
- Notas de actualización en una ventana modal con desplazamiento interno y botones separados del contenido. La interfaz que está detrás queda bloqueada.

## Retoques
- Diálogo de descarga e instalación más amplio, con fondo oscurecido y difuminado, sin iconos de cruceta y conservando controles táctiles y de mando.

## Verificación
Compilación PowerPC, empaquetado WUHB y 119 pruebas automatizadas (118 de regresión más la nueva prueba de identidad/caché de Drive). Pruebas de portadas reales JPEG/PNG, geometría y control de modales, aislamiento entre cuentas simuladas, desvinculación y recuperación correcta. El aspecto y la cuenta real requieren verificación física en Wii U.
