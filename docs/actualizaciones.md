# Actualizaciones de CreamCloud (Wii U, Android y Windows)

Desde 1.1.0, los tres clientes consultan el [catálogo firmado público](https://cubycuboy.github.io/Cream-Cloud/updates.json), sin tokens ni consultas periódicas a la API REST. El contrato y el procedimiento de publicación se documentan en [Catálogo común firmado](actualizaciones-catalogo-firmado.md). Los metadatos deben validarse antes de usar cualquier URL, y el paquete se comprueba por tamaño, SHA-256 y las garantías de instalación existentes. Las versiones anteriores de Android/Windows siguen usando el canal legado, documentado aquí para su migración; los clientes 1.1 no utilizan ese canal como alternativa sin firma.

## Canal legado (hasta 1.0.8)

En Ajustes > Actualizaciones, ambas aplicaciones consultan sin credenciales el archivo
creamcloud-updates.properties de la Release con etiqueta creamcloud-preview en CubyCuboy/Cream-Cloud.
El canal tiene una etiqueta propia para no interferir con lanzamientos de Wii U.
Tras completar el asistente, se consulta únicamente el manifiesto al iniciar si la búsqueda automática está activa. El aviso espera a Inicio y a que no haya operaciones. Permite revisar, aplazar 24 horas, omitir solo esa compilación o desactivar el aviso. Las búsquedas manuales siguen disponibles y nunca descargan nada sin confirmación. El panel muestra canal, última consulta, omisión y último fallo.

El botón de GitHub siempre lleva al repositorio fijo, no a una URL del manifiesto.

Contrato del archivo: UTF-8, esquema 1, menos de 32 KiB. Cada plataforma puede
publicarse por separado. Ejemplo de campos (usar los valores reales del binario):

    schema=1
    android.build=4
    android.version=1.0.1
    android.file=CreamCloud-Android.apk
    android.bytes=<tamaño exacto en bytes>
    android.sha256=<SHA-256 de 64 caracteres>
    android.notes=<cambios en una línea; usar \n para saltos>
    windows.build=1000001
    windows.version=1.0.1
    windows.file=CreamCloud-Windows.msi
    windows.bytes=<tamaño exacto en bytes>
    windows.sha256=<SHA-256 de 64 caracteres>
    windows.notes=<cambios>

Android compara con el versionCode instalado y Windows empaqueta el número del MSI
como major*1000000 + minor*1000 + patch. Incluir el bloque de cada plataforma con
paquete vigente en cada manifiesto, aunque una de las dos no cambie. No usar
artefactos de Actions ni publicar credenciales.

A partir del cliente 1.0.4, «Descargar e instalar» autoriza una sola entrega al instalador del sistema, sin segundo clic para el caso normal. La comprobación automática de versiones no otorga esa autorización. La entrega espera a que CreamCloud esté en primer plano, sin operaciones activas; vuelve a verificar tamaño, SHA-256, identidad y firma del paquete antes de abrirlo. Android solicita si corresponde el permiso para instalar desde esta aplicación. Cuando el usuario vuelve de ese permiso y lo ha concedido, continúa la operación sin descargar otra vez. Nunca se silencian los diálogos del SO. Si se cierra el proceso, se conserva el paquete para reanudarlo manualmente, salvo el regreso reciente de una autorización de Android ya iniciada. Abrir el instalador no equivale a confirmar que se instaló: se comprueba el build instalado al volver.

En Windows, la entrega normal exige firmas Authenticode válidas y coincidentes del binario instalado y del MSI, familia y versión esperadas. Durante la beta sin certificado existe una excepción temporal, voluntaria para cada paquete: si el usuario acepta expresamente la advertencia (antes de descargar o en la pantalla de revisión), y ambos binarios carecen realmente de firma, un MSI verificado por SHA-256 y familia/versión puede abrirse con el instalador visible del sistema. No se permiten firmas inválidas, alteradas o desconocidas. La autorización no se persiste, no se cambia UAC/SmartScreen y no se usan argumentos de instalación silenciosa. Una vez se disponga de certificado se retirará esta excepción; un lanzador firmado ya no la acepta. Un cliente anterior conserva su comportamiento original hasta que el usuario lo actualiza.

Generar metadatos localmente:

    python tools/prepare_updates_feed.py --android CreamCloud-Android.apk --android-build 4 --android-version 1.0.1 --windows CreamCloud-Windows.msi --windows-version 1.0.1

El script no firma, valida el publicador ni sube archivos. Usar paquetes previamente firmados y probados.

## Catalogo de versiones y comprobaciones en reposo

El manifiesto esquema 1 admite un campo opcional `android.label` o `windows.label` (por ejemplo, 1.0.8 Fix 1), sin cambiar la version numerica del instalador ni el build nativo. Instalar requiere build superior al actual. Los bloques `<plataforma>.history.count` (0–20) y `<plataforma>.history.1.<campo>` hasta el contador registran versiones anteriores con su build, version, file, bytes, sha256, notes y label opcional. Los archivos deben seguir publicados en creamcloud-preview y comprobarse antes de incorporar los metadatos. No incluir paquetes retirados. El selector ordena por build, muestra las notas y permite seleccionar solo builds compatibles superiores; los anteriores son de consulta, no se intenta forzar downgrade del sistema operativo.

El generador acepta `--history <manifiesto-verificado>` repetible, `--android-label`, `--windows-label`. Respeta el limite de 32 KiB y no cambia la compatibilidad con clientes antiguos.

La comprobacion automatica se realiza al iniciar y cada 30 segundos cuando la aplicacion esta en primer plano, disponible, sin operaciones ni instaladores pendientes. Los errores aumentan el intervalo hasta 16 minutos. Los avisos no se repiten mientras el aviso esta abierto; al revisarlo o aplazarlo se pospone ese build durante 24 horas. El usuario sigue confirmando la entrega al instalador.
