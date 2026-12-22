# Actualizaciones en Wii U

## Desde la consola

**Ajustes > Actualizaciones > Buscar** consulta el canal estable de Wii U en GitHub Releases. La pantalla muestra la versión de esta compilación, el paquete disponible y sus notas. No busca en segundo plano, no usa una cuenta de GitHub y no instala nada al abrir la pantalla.

Con **X · Ver notas completas**, o tocando ese botón, se abre un lector con desplazamiento propio. Usa ↑/↓ o las flechas táctiles; B regresa a la búsqueda sin cancelar ni instalar nada. Durante la búsqueda solo se muestra el estado; la descarga sí muestra su porcentaje medido.

Si un lanzamiento incluye varias plataformas, separa su texto con secciones Markdown `## Wii U`, `## Android` y `## Windows` (o `## PC`). Solo se muestran los párrafos de la sección Wii U. En un lanzamiento dedicado sin estos encabezados se usa todo el cuerpo. El lector admite hasta 16 KiB de texto de consola, sin cortar caracteres UTF-8.

**Instalar** abre una confirmación; Cancelar es la opción inicial. El asistente separa descarga, verificación e instalación. La descarga puede cancelarse. Se necesita espacio para el archivo temporal y su copia final (aproximadamente dos veces el tamaño de la descarga).

Se escribe un **WUHB aparte** en `SD:/wiiu/apps/cremacloud/`. No se reemplaza el paquete abierto, ni se escriben archivos de sistema, partidas, cuentas o preferencias. Al terminar, vuelve al menú de Wii U y abre la nueva entrada de CreamCloud. Si no arranca, puedes volver a la entrada previa. Si la consola pierde energía durante el paso final, conserva tu versión previa; una copia incompleta no se reemplaza automáticamente.

## Para preparar una publicación

1. Fija `CREAM_UPDATE_VERSION` en `update.h` a la versión que se va a compilar; usa tres componentes numéricos. Mantén el texto de Acerca de en `cream_paths.h` de acuerdo con esa compilación. El título WUHB es siempre Cream Cloud, sin número de versión.
2. Prueba el WUHB en Aroma, incluidas las partidas y la vuelta al menú. Verifica que el WUHB sea redistribuible antes de publicarlo; revisa licencias de las dependencias incluidas, especialmente FFmpeg si la compilación tiene vídeo.
3. Para una publicación estable, usa un tag **`wiiu-vX.Y.Z`** y adjunta **`Cream-Cloud-WiiU-X.Y.Z.wuhb`** a la release del repositorio `CubyCuboy/Cream-Cloud`. No marques la release como borrador ni como pre-release. Incluye las notas en el cuerpo.
4. Comprueba que la API de GitHub informa un tamaño y un campo `digest` SHA-256 para el WUHB. El asistente valida ambos y la cabecera WUHB. El origen y el digest se autentican por HTTPS con GitHub; no son una firma independiente del mantenedor.

Ejemplo de nomenclatura: tag `wiiu-v0.7.1`, archivo `Cream-Cloud-WiiU-0.7.1.wuhb`. Esto no publica ninguna versión. Los lanzamientos de Android y Windows no se ofrecen en este canal.
