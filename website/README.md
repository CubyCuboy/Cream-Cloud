# CreamCloud · sitio oficial Firebase Hosting

Este directorio contiene una reconstrucción estática del sitio que ya estaba publicado en https://creamcloud-516301.web.app/. Conserva la marca, la ilustración de la portada, el logotipo, la verificación del dominio y las dos páginas legales originales **sin modificación de bytes**. La portada se amplía con descargas, instrucciones, compatibilidad, FAQ, ayuda, historial y el enlace Ko-fi oficial. No se añadió OAuth, base de datos, seguimiento ni una API por usuario.

## Producción

- Proyecto y sitio: `creamcloud-516301`.
- Raíz de Hosting: `public/`; `original/` y `tests/` no se sirven.
- `public/updates.json`: copia íntegra del catálogo firmado servida en producción. La secuencia aumenta con nuevas publicaciones.
- La clave pública RSA de 3072 bits y su huella están fijadas en `public/catalog-key.mjs`. No hay clave privada ni credenciales en el sitio.
- `public/catalog.mjs` verifica RS256 sobre los bytes exactos del payload, valida esquema/identidad del repositorio y URL de cada paquete, ordena por versión/build, limita tamaño y rechaza retrocesos conocidos. La comprobación utiliza Web Crypto (HTTPS o localhost).
- Cada descarga solo se presenta cuando la versión publicada aparece en su canal del catálogo firmado. La UI no usa GitHub REST API; consulta solo `/updates.json` del mismo origen.
- Los enlaces salen solamente del catálogo verificado; la página no comprueba automáticamente los bytes del paquete descargado. Se muestra el SHA-256 firmado para comprobarlo antes de instalar.
- Cache-Control de `/updates.json`: `no-cache, max-age=0, must-revalidate`; sin redirecciones, reescrituras genéricas ni service worker. Los módulos JS se entregan sin caché persistente obligatoria.
- Desde el navegador local, fallo de firma, esquema, conexión o reversión oculta los enlaces concretos y muestra el error. El almacenamiento local solo recuerda secuencia/huella públicas; si no está disponible, no existe esa protección de reversión entre sesiones.
- Originales recuperados de las URLs públicas: `/`, `/privacidad.html`, `/terminos.html`, `/site.css?v=2`, `/creamcloud.png`. No se pudo recuperar el proyecto fuente privado del sitio, solo los recursos estáticos publicados; el inventario registra sus hashes. No se detectaron otras dependencias originales. `robots.txt` y `sitemap.xml` devolvían 404; ahora se incluyen.

## Prueba local sin despliegue

Requiere Node.js 20+ con Web Crypto global (comprobado en Node 24) y opcionalmente Python 3 y Microsoft Edge.
```powershell
node tests/catalog.test.mjs
python tests/browser_smoke.py
```

Para inspeccionar manualmente, desde esta carpeta inicia `python -m http.server 8765 --bind 127.0.0.1 --directory public` y abre http://127.0.0.1:8765/. No se expone fuera del equipo. El test de navegador usa un servidor local y perfiles temporales independientes, también simulando una firma alterada.

## Despliegue (solo cuando se autorice)

Desde esta carpeta, después de verificar la cuenta autorizada y el proyecto:
```powershell
firebase projects:list
firebase hosting:sites:list --project creamcloud-516301
firebase deploy --only hosting --project creamcloud-516301
```
Si hay varias cuentas de Firebase CLI, añade `--account <cuenta-autorizada>` a cada comando. No hay que editar IAM, Google Cloud OAuth ni políticas de Drive. Nunca se debe ejecutar el despliegue desde otra carpeta ni sin seleccionar explícitamente el proyecto.

Tras el despliegue, comprobar HTTPS, portada, páginas legales y `/updates.json` (status 200, JSON, fecha/secuencia/firma/hash idénticos al archivo local y Cache-Control correcto). Verificar que los enlaces visibles correspondan al catálogo. No anunciar 1.1 hasta que los tres paquetes públicos hayan sido aprobados, publicados y verificados, y el catálogo nuevo se sirva realmente.

## Siguiente publicación autorizada

1. Publicar y comprobar los bytes y hashes de los artefactos oficiales en el repositorio CubyCuboy/Cream-Cloud.
2. Generar el catálogo firmado con las herramientas del proyecto y una secuencia estrictamente creciente; nunca copiar la clave privada aquí.
3. Solo después de aprobar la publicación real, copiar el archivo firmado **íntegro** (sin editar, reformatear ni reconstruir) a `public/updates.json` con `Copy-Item -LiteralPath <catálogo-firmado-aprobado> -Destination public/updates.json`.
4. Ejecutar `node tests/catalog.test.mjs` y la prueba de navegador. Comprobar que la secuencia y las versiones corresponden exactamente a la publicación.
5. Desplegar Hosting con el comando anterior y comprobar de nuevo desde HTTPS. Mantener una copia del catálogo previo fuera de public, para auditoría; no volver a publicar una secuencia antigua a clientes que ya hayan visto una posterior.

Para comprobar los archivos publicados exactamente: `python tools/verify_deployed.py`.
