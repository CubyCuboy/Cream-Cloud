# Actualizaciones de CreamCloud en Android y Windows

En Ajustes > Actualizaciones, ambas aplicaciones consultan sin credenciales el archivo
creamcloud-updates.properties de la Release con etiqueta creamcloud-preview en CubyCuboy/Cream-Cloud.
El canal tiene una etiqueta propia para no interferir con lanzamientos de Wii U.
No se consulta al arrancar y permite descargar con confirmación y verificar tamaño y suma antes de guardar. No ejecuta el instalador.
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

Antes de activar la instalación interna:
- Android: definir canal APK directo o Play, mantener applicationId y la firma
  de la instalación destinataria. El build de prueba actual es 0.8, versionCode 3,
  con llave de depuración. No distribuir esa llave ni intentar reemplazar mediante
  una firma incompatible.
- Windows: confirmar el MSI, fijar su identidad de migración y un publicador
  firmado. Verificar una instalación y una actualización real de MSI con datos de prueba.
- Una suma SHA-256 en el mismo canal no comprueba por sí sola quién publicó un
  paquete. Verificar publicador y binario antes de abrir el instalador, confirmar
  con el usuario y no salir de la app durante una transferencia.
- Quedan por implementar comprobación del publicador, confirmación de instalación, entrega al instalador
  del sistema y reporte de resultado al reabrir. Wii U no se toca en esta etapa.

Generar metadatos localmente:

    python tools/prepare_updates_feed.py --android CreamCloud-Android.apk --android-build 4 --android-version 1.0.1 --windows CreamCloud-Windows.msi --windows-version 1.0.1

El script no firma, valida el publicador ni sube archivos. Usar paquetes previamente firmados y probados.
