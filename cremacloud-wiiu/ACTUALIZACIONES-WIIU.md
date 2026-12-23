# Actualizaciones en Wii U

## Desde la consola

**Ajustes > Actualizaciones > Buscar** consulta el canal estable de Wii U en GitHub Releases. La pantalla muestra la versión de esta compilación, el paquete disponible y sus notas. La búsqueda automática consulta metadatos como máximo una vez por arranque, cuando Inicio está libre. No requiere una cuenta ni descarga o instala el WUHB sin confirmación. El aviso no interrumpe una transferencia, vídeo, asistente inicial ni otra ventana; si hay una versión superior, ofrece abrir el asistente, recordar mañana, omitir solo esa versión o apagar la búsqueda. La búsqueda manual siempre ignora la omisión y sigue disponible.

**Y · Opciones y diagnóstico** permite volver a activar la búsqueda, comprobar manualmente y consultar canal, versión, hora local de la última búsqueda, versión omitida, fallo anterior y ubicación del respaldo. La pantalla de descarga indica datos recibidos y velocidad media real; las etapas de tamaño desconocido no inventan porcentajes.

Con **X · Ver notas completas**, o tocando ese botón, se abre un lector con desplazamiento propio. Usa ↑/↓ o las flechas táctiles; B regresa a la búsqueda sin cancelar ni instalar nada. Durante la búsqueda solo se muestra el estado; la descarga sí muestra su porcentaje medido.

Si un lanzamiento incluye varias plataformas, separa su texto con secciones Markdown `## Wii U`, `## Android` y `## Windows` (o `## PC`). Solo se muestran los párrafos de la sección Wii U. En un lanzamiento dedicado sin estos encabezados se usa todo el cuerpo. El lector admite hasta 16 KiB de texto de consola, sin cortar caracteres UTF-8.

**Instalar** abre una confirmación; Cancelar es la opción inicial. El asistente separa descarga, verificación e instalación. La descarga puede cancelarse. Se necesita espacio para el archivo temporal y su copia final (aproximadamente dos veces el tamaño de la descarga).

La actualización se descarga y verifica en un archivo oculto de preparación junto al **WUHB que Aroma está ejecutando**, identificado por su API. No se toca el ejecutable activo durante la descarga. Al terminar, todos los controles quedan bloqueados excepto **Volver al menú de Wii U**. Al pulsarlo, se cierran los lectores del paquete, se desmonta el contenido abierto a través de Aroma y se reemplaza el archivo únicamente después de validar el tamaño y SHA-256; se vuelve al menú del sistema mediante ProcUI. No se relanza la aplicación automáticamente.

La versión anterior se conserva como respaldo. En caso de fallo, se mantiene el ejecutable anterior o una copia recuperable `CreamCloud-Recovery-*.wuhb`; los archivos de partidas, cuentas, medios y configuración no son reemplazados. Si Aroma no permite identificar o liberar el WUHB, no se fuerza la sustitución: la descarga queda preparada para reintentar o actualizar manualmente. El último resultado se registra en `confi/update-result.txt` y en el registro técnico. Se requiere validar el ciclo completo en hardware real antes de publicar una actualización OTA estable.

## Arranque de prueba y recuperación

Al actualizar **desde la entrega con este actualizador**, el ejecutable anterior se mueve primero a un WUHB de recuperación junto al original. Después de verificar el nuevo archivo se conserva como **`SD:/wiiu/apps/CreamCloud-Recovery/Previous-<id>.wuhb`**. Si falla ese último movimiento, queda **`CreamCloud-Recovery-<id>.wuhb`** en la carpeta original. Nunca se reemplaza un respaldo existente. Estos son ejecutables independientes; también pueden copiarse a la instalación principal con la consola apagada, después de preservar aparte el paquete fallido. No se inicia ni restaura nada en remoto.

El recibo de intento guarda versión, destino exacto y respaldo. El primer arranque en primer plano confirma la ruta real del ejecutable, la versión y la presencia del respaldo antes de escribir `confi/update-boot-ok.txt`; un archivo descargado o una copia abierta desde otro directorio no basta. No significa que ya se hayan probado todas las funciones en consola.

**Primera prueba, desde 0.9 Fix:** el actualizador que hace la instalación es el anterior. Tras un cambio correcto deja `.CreamCloud-previous-<id>.bak` junto al ejecutable instalado. Si la nueva app abre, **Opciones y diagnóstico → Habilitar este respaldo** permite convertir el único candidato reconocido de esa carpeta en un WUHB ejecutable sin sobreescribir el principal. Si no abre, apaga completamente la consola y, desde la PC, **copia** ese `.bak` identificado a `SD:/wiiu/apps/CreamCloud-Recovery/Previous.wuhb` (crea la carpeta si falta; usa otro nombre si ya existe). Conserva el original y prueba el respaldo localmente en Aroma. Si hay varios `.bak`, no se adivina el correcto; usa la copia conocida de la parte uno. Las preferencias, cuentas y partidas no se restauran ni se tocan con este procedimiento.

## Para preparar una publicación

1. Fija `CREAM_UPDATE_VERSION` en `update.h` a la versión que se va a compilar; usa tres componentes numéricos. Mantén el texto de Acerca de en `cream_paths.h` de acuerdo con esa compilación. El título WUHB es siempre Cream Cloud, sin número de versión.
2. Prueba el WUHB en Aroma, incluidas las partidas y la vuelta al menú. Verifica que el WUHB sea redistribuible antes de publicarlo; revisa licencias de las dependencias incluidas, especialmente FFmpeg si la compilación tiene vídeo.
3. Para una publicación estable, usa un tag **`wiiu-vX.Y.Z`** y adjunta **`Cream-Cloud-WiiU-X.Y.Z.wuhb`** a la release del repositorio `CubyCuboy/Cream-Cloud`. No marques la release como borrador ni como pre-release. Incluye las notas en el cuerpo.
4. Comprueba que la API de GitHub informa un tamaño y un campo `digest` SHA-256 para el WUHB. El asistente valida ambos y la cabecera WUHB. El origen y el digest se autentican por HTTPS con GitHub; no son una firma independiente del mantenedor.

Ejemplo de nomenclatura: tag `wiiu-v0.7.1`, archivo `Cream-Cloud-WiiU-0.7.1.wuhb`. Esto no publica ninguna versión. Los lanzamientos de Android y Windows no se ofrecen en este canal.
