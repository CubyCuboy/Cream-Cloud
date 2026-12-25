# Catálogo firmado de actualizaciones (CreamCloud 1.1)

## Formato y frontera de confianza

Desde 1.1 los clientes consultan un único documento público, sin autenticación:

`https://creamcloud-516301.web.app/updates.json`

El publicador **no** es un servicio de ejecución de la app. Se ejecuta localmente por el mantenedor, usando metadatos de las releases públicas oficiales. No modifica GitHub ni descarga instaladores, APK, WUHB o contenido multimedia. No introducir tokens, credenciales ni claves privadas en el repositorio, en el sitio de Firebase, en Actions, en la aplicación ni en las notas. La firma del catálogo no sustituye las comprobaciones de identidad/firma del instalador ni del paquete, ni autoriza instalar automáticamente.

- Sobre JSON exacto: `{schema:1,alg:"RS256",keyId:"<sha256 SPKI>",payload:"<base64>",signature:"<base64>"}`. Ambos base64 son estándar, con relleno cuando corresponde, sin separadores.
- Payload UTF-8 firmado **tal cual**: `{schema:1,sequence:1,publishedAt:<segundos UTC>,channels:{wiiu:[...],android:[...],windows:[...]}}`. El serializador ordena las claves, sin espacios, conserva caracteres Unicode. Las firmas RSA-3072/e65537, PKCS#1 v1.5 + SHA-256, se calculan sobre los bytes descodificados del payload, no sobre una reserialización.
- Secuencia positiva de hasta 2147483647. Inicio en 1; cada siguiente publicación debe superar la secuencia del último sobre servido, verificado con la misma clave. No reutilizar una secuencia con distintos bytes. Conservar el último sobre y no reinicializar el contador al restaurar contenido del sitio. La hora de publicación no debe retroceder.
- Límite total del sobre: 512 KiB. Wii U: hasta 30 releases, de mayor a menor versión, estables y con etiqueta dedicada `wiiu-vX.Y.Z[-fixN]`; exactamente el WUHB `Cream-Cloud-WiiU-X.Y.Z[-fixN].wuhb`, publicado, con URL oficial canónica, tamaño 64 B–192 MiB y digest real. Se excluyen paquetes no compatibles (por ejemplo, un ZIP antiguo sin WUHB dedicado) y prereleases.
- Android/Windows: hasta 21 versiones por plataforma, orden ascendente por build, con `version,build,label,notes,file,bytes,sha256,tag`. Tamaño máximo 1 GiB. Para migración, la release `creamcloud-preview` (beta ya publicada) conserva el catálogo histórico. Releases futuras explícitas `android-windows-vX.Y.Z` deben ser estables y su etiqueta debe coincidir con la versión numérica.
- Una misma build no puede señalar a distintos archivos, bytes, hashes, versiones, notas o etiquetas de presentación; nunca se asigna un binario a dos builds. Única excepción de tag: el puente legado puede publicar dos copias idénticas bajo `creamcloud-preview` y `android-windows-vX.Y.Z`, si ambos assets publicados se verifican independientemente (nombre, tamaño, SHA-256 y URL canónica) y todos los demás campos del descriptor coinciden exactamente. En una build nunca firmada se elige la release estable; para una build ya firmada se conserva el tag original y se rechaza reasignarla aunque exista una copia idéntica. Duplicados dentro de un mismo input, o una duplicación del mismo tag entre inputs, se rechazan. No se añade un digest inventado ni se sustituye un archivo firmado bajo la misma identidad. Los historiales anteriores solo se conservan si los assets siguen publicados y coinciden. Publicar una versión nueva con identidad única para cualquier binario cambiado.
- El catálogo no contiene tokens ni claves privadas. La clave pública fijada en los clientes debe coincidir con el descriptor JSON `{"alg":"RS256","keyId":"<hex sha256 SPKI>","publicKeySpkiBase64":"<DER SPKI base64>"}`. El mantenedor custodia la privada externa RSA-3072; la rotación requiere plan cliente + clave pública nueva, fuera del alcance de este publicador.

## Preparación manual sin publicar

Requisitos: Python 3.9+ y `cryptography` (entorno virtual local recomendado, versión actual revisada por el mantenedor).

1. Verificar aplicaciones y publicar primero sus paquetes de release. No dirigir el feed a artefactos de Actions ni a drafts. Conservar nombres versionados únicos si se desean entradas históricas.
2. Obtener con el rol autorizado un token temporal en la variable de entorno `GH_TOKEN`, únicamente para consulta de metadatos. Ejecutar:

       python tools/publish_update_catalog.py discover --output public-release-metadata.json

   La consulta fija es la API GitHub de `CubyCuboy/Cream-Cloud`; comprueba que el repositorio sea público, descarta drafts/no publicados, recorre páginas y conserva para los candidatos solo los campos necesarios (incluyendo `published_at` y el estado de cada asset). Rechaza redirecciones. Borrar GH_TOKEN del entorno al terminar. Si ya se dispone de una captura autenticada y verificada, se admite el mismo objeto `{"repository":"CubyCuboy/Cream-Cloud","releases":[...]}` sin llamar a la red; debe preservar los valores oficiales, sin completar datos ausentes artificialmente.
3. Obtener por separado **el archivo de propiedades exacto publicado** de la release legacy `creamcloud-preview` (no copiar/pegar ni transformar el fin de línea; tamaño máximo 32 KiB). El script verifica su SHA-256 y tamaño contra el asset público, después valida cada descriptor y cada nombre, URL, digest y tamaño de paquete contra los metadatos. Si no coincide, detenerse y corregir el release real o la fuente; no desactivar verificaciones.
4. Para versiones companion explícitas posteriores, preparar `verified-companion.json` con dos listas, `{"android":[],"windows":[]}`. Cada entrada normalizada contiene los ocho campos indicados arriba. Solo debe registrar builds comprobadas por el mantenedor, con las notas reales y metadatos coincidentes con la release correspondiente. No rellenar a partir de suposiciones.
5. Firmar offline con la clave privada externa. El archivo de salida debe ser nuevo, nunca el último catálogo publicado (para conservar el anterior y poder comparar). Ejemplo de primera firma:

       python tools/publish_update_catalog.py build --releases public-release-metadata.json --legacy creamcloud-updates.properties --public-key manifest-public-key.json --private-key /ruta/externa/manifest-rsa3072.pem --initial --sequence 1 --output updates.json

   Para cada actualización posterior reemplazar `--initial` por `--previous /ruta/segura/ultimo-updates.json` y subir `--sequence` estrictamente. Añadir `--companion verified-companion.json` cuando corresponda. `--published-at` sirve para fixture/reproducción; en producción omitir (hora UTC actual).
6. Validar por segunda vez antes de publicar:

       python tools/publish_update_catalog.py verify --public-key manifest-public-key.json --envelope updates.json

   Comparar los contadores y los cambios de versiones con las releases aprobadas. Confirmar los binarios independientemente. El publicador rechaza duplicados incompatibles o dentro de un mismo input, digests ausentes, tamaños incorrectos, URL no canónica, tags no permitidos, cambios de hash bajo una identidad previa, secuencias inválidas y firmas que no coinciden con la clave pública. No descarga el contenido de los paquetes: los hashes provienen de la API oficial y de los descriptores exactos publicados; el cliente verifica nuevamente los bytes descargados.

## Puente para actualizar clientes anteriores a 1.1 sin perder el historial

- Conservar el `creamcloud-updates.properties` exacto ya publicado de 1.0.8 de forma local y todos sus assets. No sustituir ni borrar los APK/MSI de 1.0.8, 1.0.7, 1.0.6, 1.0.4 y 1.0.3. El manifiesto para los clientes antiguos debe señalar a los nuevos paquetes 1.1 como actuales, y copiar los cinco descriptores completos anteriores como histórico por plataforma (incluido el actual 1.0.8, ahora histórico). Conservar versión, build, archivo, tamaño, SHA-256, notas y label; no transformar los valores al volver a serializar Properties. Verificar los paquetes existentes y los de 1.1 independientemente.
- El preparador antiguo `prepare_updates_feed.py --history` importa la entrada actual de cada archivo, no las entradas de historial anidadas. Pasar solo el manifiesto de 1.0.8 a ese argumento perdería las cuatro entradas más antiguas: generar los cinco registros a partir de su manifiesto verificado completo o proporcionar cinco fuentes actuales verificadas distintas.
- Publicar exactamente los mismos bytes, con los mismos nombres, de cada APK/MSI aprobado de 1.1 en la release estable y en la release preview. Después de verificar ambos uploads, el descriptor de 1.1 estable para el catálogo firmado debe coincidir campo por campo con el nuevo actual del manifiesto legacy. El catálogo firmado seguirá usando la release preview para los cinco builds anteriores ya firmados; para las builds nuevas elegirá la release estable.
- Mantener el último sobre firmado y aumentar la secuencia. No anunciar el puente ni modificar el manifest público hasta contar con aprobación de los paquetes, comprobación de sus tamaños/digests/identidades, y preservación íntegra del historial. Si desaparece el asset originalmente firmado, no sustituirlo silenciosamente por otro tag.

## Publicación en Firebase Hosting (operación del mantenedor)

1. Mantener la web estática de CreamCloud en el proyecto `creamcloud-516301`, con configuración de Hosting exclusivamente y el archivo `public/updates.json`. La web consulta ese mismo catálogo y verifica la firma antes de mostrar las versiones y descargas. Los paquetes permanecen en las releases de GitHub.
2. Copiar al directorio público el sobre exacto ya firmado, sin modificarlo. Comprobar el proyecto y el sitio de destino, probar localmente y desplegar solo Hosting con `firebase deploy --only hosting --project creamcloud-516301` desde el directorio de la web. La CLI del publicador no despliega por sí sola. Configurar `Cache-Control: no-cache` para permitir revalidación, y conservar los sobres anteriores fuera del sitio. No publicar la clave privada ni enviar credenciales al repositorio.
3. Comprobar por HTTPS que la URL fija responde 200 con el sobre exacto (comparar SHA-256 del documento servido con el preparado). Guardar ese documento como referencia de secuencia de la siguiente publicación. No anunciar el canal hasta que la URL sirva y el catálogo se verifique con la clave pública fijada.
4. Mantener `creamcloud-updates.properties` y las releases existentes para clientes anteriores a 1.1; la migración al catálogo firmado no elimina ni modifica retroactivamente los paquetes ya publicados. Los clientes 1.1 no necesitan tokens de GitHub; deben rechazar un sobre inválido, no degradarse al manifiesto antiguo.

## Pruebas locales

`python tools/test_publish_update_catalog.py` usa metadatos sintéticos y genera una clave RSA-3072 **solo de prueba**, efímera; no carga la clave de producción ni contacta GitHub. Comprueba determinismo, firma, modificaciones/tamper, formato, exactitud de los assets, secuencia, orden, límites, rechazo de tags incorrectos, retención y propiedades históricas.

## Respaldo del catálogo desde Wii U 1.2

- Firebase continúa siendo la fuente principal. La URL alternativa es `https://raw.githubusercontent.com/CubyCuboy/Cream-Cloud/update-catalog/updates.json`, un archivo estático, no la API REST de GitHub.
- Publicar un único sobre firmado por secuencia. Copiar **los mismos bytes** a Firebase Hosting y a `updates.json` en la rama exclusiva `update-catalog` de GitHub, mediante un commit normal y sin reescribir el historial. No se requiere activar GitHub Pages; Firebase conserva la web oficial.
- Antes de firmar, leer y verificar ambas fuentes y usar la secuencia válida más reciente como referencia, conservando una copia de los catálogos anteriores. No firmar dos contenidos distintos con la misma secuencia. Después de la publicación, comprobar con HTTPS, CA incluida y sin redirecciones, la firma, secuencia y SHA-256 exacto de ambas copias. Si la caché CDN de GitHub demora, esperar la revalidación en la URL normal; no generar una secuencia nueva para forzarla.
- Los clientes Wii U 1.2 verifican la misma clave y el mismo límite de secuencia persistente entre orígenes. Un error de Firebase o ausencia de una oferta nueva permite consultar el respaldo. Una comprobación sin oferta nueva consulta el respaldo como máximo cada cinco minutos por sesión, con espera progresiva independiente por origen (30 segundos hasta 15 minutos, respetando Retry-After); respuestas antiguas, alteradas o sin firma no sustituyen la copia validada. Un catálogo que no ofrece una versión más nueva no equivale a una autenticación exitosa de cualquier dato de otra fuente. La instalación sigue verificando el paquete por separado.
- Las versiones Android y Windows 1.1 mantienen su comportamiento existente; su catálogo permanece íntegro al publicar una versión Wii U.
