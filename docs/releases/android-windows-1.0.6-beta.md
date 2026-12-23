# CreamCloud Android y Windows 1.0.6 Beta

Incluye la entrega local 1.0.5 y sus correcciones posteriores.

## Nuevos contenidos
- Importación de cuentas locales de Cemu/Fractal compatibles como cuenta adicional o predeterminada, elección de destino y confirmación con respaldo. Solo se ofrece establecer predeterminada cuando se puede verificar la configuración real del emulador.
- Continuación de descargas interrumpidas desde Actividad/Pendientes, con bloques ya verificados y oferta vigente. Durante la sesión se conserva un checkpoint de memoria acotado; no se promete reanudar después de reiniciar la aplicación.

## Bugs y correcciones
- Retrato Mii de mayor calidad con el raster original disponible y caché local; el formato anterior reducido se conserva únicamente donde lo necesita la compatibilidad.
- Validación de identidad del destino y de la configuración XML del emulador. Se crea una cuenta local sin sobrescribir las existentes, conservando partidas y sin copiar credenciales de red.

## Retoques
- Formato adaptable de tamaños B, KB, MB, GB y etiquetas en español e inglés.
- Conserva actualización guiada, verificación de descarga y preferencias de la versión anterior. En Windows se mantiene la excepción temporal del MSI sin Authenticode solo con consentimiento explícito y advertencias propias del sistema.

## Verificación
- 172 pruebas JVM correctas, incluida la descarga real de GameTDB y reanudación desde bloques verificados. Validación en emuladores y dispositivos reales pendiente.
