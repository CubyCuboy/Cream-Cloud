# Idiomas de CreamCloud (Android y PC)

Los catálogos compartidos están en `shared/src/commonMain/composeResources/files/strings/`:
- `es.json`: español (idioma efectivo de respaldo).
- `en.json`: inglés.

No es necesario duplicar traducciones para Android y Windows. Los recursos se empaquetan con ambas aplicaciones, así que funcionan sin conexión.

El primer paso del asistente y **Ajustes → Idioma** ofrecen **Detectar del sistema** (predeterminado), **Español** e **English**. La detección usa el idioma de visualización del sistema: en y sus variantes eligen inglés; es y los idiomas que todavía no se admiten eligen español. CreamCloud guarda la preferencia, no el resultado detectado. Las preferencias anteriores es y en se conservan como selecciones explícitas.

En Ajustes el cambio se aplica inmediatamente y se guarda. En el asistente, la selección se puede revisar desde **Revisión** y se guarda al terminar; salir del asistente de prueba restaura el idioma previo.

## Añadir un texto o idioma
1. Elige una clave estable y descriptiva y agrégala a ambos catálogos.
2. Usa `tr("clave")` desde Compose o código de servicio. Los argumentos se expresan como `{0}`, `{1}`, etc. en el recurso y se pasan a `tr("clave", valor, ...)`. El orden puede cambiar según el idioma. No concatenes frases traducidas si pueden ser una sola plantilla.
3. Para campos de un enum, guarda la clave y resuélvela con un getter; no guardes una traducción en la inicialización del enum.
4. Para un idioma nuevo, agrega el código efectivo a AppLanguage y distribuye el JSON con ambos empaquetados de plataforma. Agrega la opción a LanguagePreference con un valor persistente estable y una clave de nombre; amplía su detección en LanguagePreference.resolve. Añade los recursos de respaldo de Android/JVM si el cargador de Compose no puede leerlos.
5. Comprueba que **Idioma** sea el primer paso del asistente y que la nueva opción aparezca también en Ajustes y en Revisión. Ejecuta AppLocalizationTest, FirstRunNavigationTest y AppCatalogPackagingTest.

Los códigos de protocolo, identificadores, rutas, categorías canónicas de Drive (por ejemplo Saves, Cuentas y Multimedia), nombres de guardados y archivos y metadatos ya almacenados no se traducen al guardarlos. Los nombres técnicos se transforman solo al mostrarlos. Los registros históricos y mensajes de otras aplicaciones pueden conservar el texto original. El contenido dinámico de juegos, cuentas, documentos o releases de GitHub no se traduce.
