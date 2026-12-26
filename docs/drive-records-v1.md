# Registros de Nube v1

Android, PC y Wii U comparten el nombre reservado `.creamcloud-meta-v1.txt` (JSON UTF-8, MIME text/plain). Las carpetas y slots nuevos escriben el archivo antes de publicar el nombre definitivo. Su copia en appProperties permite una lectura rápida. En archivos binarios independientes los mismos campos se almacenan en appProperties de Drive (no se confunden con el registro de la carpeta).

Ejemplo interoperable:
```json
{"schema":1,"details":{"kind":"save","titleId":"00050000101c9500","uploadedFrom":"Wii U","uploadedAt":"2026-12-04T15:03:00Z","updatedFrom":"PC","updatedAt":"2026-12-22T04:03:00Z","sizeBytes":"4096"}}
```

- Se conserva origen y subida al actualizar un slot; updatedFrom/updatedAt identifican la última revisión. modifiedTime sigue siendo el dato de Drive, no se confunde con updatedAt. Si falta la fecha original, la interfaz lo indica como creación en Drive.
- Android/PC leen el TXT cuando faltan propiedades y al consultar detalles (incluidos slots). Las peticiones son acotadas y no bloquean el acceso a los datos existentes si la copia no es legible; al haber dos versiones de los campos de revisión se prefiere la de fecha más reciente.
- El nombre reservado no se lista, renombra, incorpora a un respaldo ni ofrece para eliminar individualmente desde CreamCloud. No es una protección de acceso frente a clientes externos con acceso a Drive.
- No se interpreta texto del registro como instrucciones. Se rechaza formato/schema desconocido, tamaño excesivo, registros duplicados y campos malformados.
- La sustitución de slots publica el nuevo respaldo antes de mover el anterior a la papelera. Si una respuesta de publicación se pierde, se evita borrar la copia potencialmente publicada.

## Avatar de cuenta Mii

En `details` de una carpeta con `kind: account`, el avatar es opcional. Solo se guarda si se obtuvo una imagen real asociada inequívocamente al perfil del respaldo. Los campos adicionales son:

- `miiAvatarFormat`: `rgba32-v1`, imagen de 32 × 32 píxeles en RGBA de 8 bits (4096 bytes).
- `miiAvatarProfile`: ID hexadecimal del perfil de Wii U de ocho caracteres, comenzando por 8.
- `miiAvatarData`: Base64 canónico de los píxeles, 5464 caracteres.
- `miiAvatarSha256`: SHA-256 hexadecimal en minúsculas de los 4096 bytes originales.

El registro sigue limitado a 8192 bytes y permanece oculto en las tres aplicaciones. La imagen no se replica en appProperties. Los lectores descartan avatares incompatibles, excesivos, alterados o completamente transparentes; muestran el icono genérico si el respaldo es antiguo, no incluye imagen o contiene varios perfiles sin asociación inequívoca. No se requiere descargar el ZIP completo para visualizar un avatar registrado.


### Extensión de retrato nativo (Wii U Fix)

El JSON v1, los 4096 bytes RGBA de compatibilidad y su límite de 8192 bytes se mantienen para Android/PC 1.0.7 y lectores previos. El respaldo no se modifica. Wii U puede guardar una mejora opcional, obtenida de la imagen real del mismo perfil de ACT o `miiimg00.dat`, con hasta 96 × 96 píxeles y proporciones conservadas. Una fuente menor no se presenta como una captura de mayor resolución.

El objeto `miiAvatarHigh` contiene `format: rgba-zlib-v2`, `profile`, `legacySha256` (digest del v1), `side` (33–96), `bytes` (número de bytes comprimidos, máximo 17700), `data` (RGBA comprimido lossless zlib en Base64 canónico) y `sha256` (digest de los píxeles RGBA descomprimidos). Si no cabe junto al registro legado en 8192 bytes, se conserva intacto el v1 y, opcionalmente, el objeto se almacena en el campo `description` del **mismo TXT reservado**, con límite de 24576 caracteres. No se crean archivos adicionales ni se alteran descripciones del respaldo del usuario. Si el servidor rechaza la descripción, se conserva normalmente el avatar v1 y se publica el respaldo de cuentas. Si se cancela la subida explícitamente, se conserva el flujo de cancelación existente.

Se verifica que perfil y SHA-256 del avatar legado coincidan, y se validan longitud, digest, dimensiones y opacidad del avatar nuevo antes de usarlo. El retrato es decorativo; estos digests son comprobaciones de integridad, no autorización de identidad. Los clientes anteriores ignoran la extensión y siguen mostrando el avatar v1. Las fotos antiguas no contienen detalles recuperables: los nuevos lectores suavizan su muestreo, sin inventar una imagen diferente. Wii U genera las vistas de 28, 32 y 44 píxeles fuera de la pintura con filtrado por área y alfa premultiplicada; no descarga el ZIP online para mostrar el Mii.

El valor opcional `accountBundle: all-with-saves` se escribe solo cuando el respaldo abarca todas las cuentas y contiene realmente un archivo de partidas; permite distinguir el paquete con un icono propio. Los lectores anteriores ignoran este campo.
