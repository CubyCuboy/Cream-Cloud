# CreamCloud Android y Windows 1.0.4 Beta

## Nuevos contenidos
- Acción única «Descargar e instalar»: tras validar la descarga, abre el instalador del sistema cuando CreamCloud está en primer plano y no hay operaciones activas.
- Android permite continuar después de conceder el permiso del sistema para instalar aplicaciones; el paquete se vuelve a comprobar sin descargarlo otra vez. La firma de Android sigue siendo obligatoria para actualizar la app existente.
- Windows: alternativa temporal y opcional para la beta sin Authenticode. Solo con consentimiento explícito, SHA-256 y familia/version MSI verificadas, y si tanto el lanzador instalado como el MSI realmente carecen de firma. Las firmas inválidas o manipuladas se bloquean; no se deshabilitan los avisos ni UAC, ni se ejecuta el instalador en modo silencioso.

## Bugs y correcciones
- El actualizador ya no deja únicamente el archivo guardado sin una acción de continuación. Los permisos pendientes, fallos y reintentos tienen estados propios.
- Evita relanzamientos duplicados tras volver de otra pantalla, esperar tareas o restaurar la sesión. No instala nada por una consulta automática de versiones.
- Se oculta la ruta extensa de almacenamiento en la interfaz; contenido, notas y botones conservan áreas independientes.

## Retoques
- Estado de descarga, verificación y entrega al instalador más legible en móvil y escritorio.
- Advertencia explícita y opcional por cada actualización Windows sin certificado; se retirará cuando la aplicación disponga del certificado de firma.
- Se conservan datos, preferencias, idiomas y canal de actualizaciones anterior.

**Importante:** si la versión que tienes instalada es una antigua que únicamente descarga el paquete, instala manualmente el APK/MSI de 1.0.4 una vez. Las mejoras de instalación forman parte del nuevo actualizador. Android y Windows conservan la confirmación propia del sistema operativo.

## Verificación
- 158 pruebas JVM correctas, compilación Android release y paquete MSI correctos.
- APK de producción firmado con la misma clave de la versión anterior; MSI sin Authenticode, familia de actualización y accesos directos verificados.
- Instalación real en los dispositivos aún no comprobada.
