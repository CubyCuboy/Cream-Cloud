# Actualizaciones de CreamCloud en Android y Windows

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

Después de confirmar la descarga se comprueban los bytes y SHA-256. «Abrir instalador» es otra acción explícita: antes de delegar en el sistema vuelve a comprobar la copia, confirma que ha terminado la actividad y comprueba el publicador. Android exige el mismo nombre de paquete, firmante y versionCode previsto superior al instalado; puede requerir que la persona autorice esta fuente en los Ajustes del sistema. En Windows sólo se abre el MSI si el lanzador instalado y el MSI tienen firmas Authenticode válidas con el mismo certificado. Una compilación sin firma, de desarrollo o con firma no coincidente no ejecuta un instalador. No se silencian los diálogos del sistema. Nunca se confunde «instalador abierto» con una instalación confirmada.

Generar metadatos localmente:

    python tools/prepare_updates_feed.py --android CreamCloud-Android.apk --android-build 4 --android-version 1.0.1 --windows CreamCloud-Windows.msi --windows-version 1.0.1

El script no firma, valida el publicador ni sube archivos. Usar paquetes previamente firmados y probados.
