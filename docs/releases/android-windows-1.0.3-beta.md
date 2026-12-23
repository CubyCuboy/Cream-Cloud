# CreamCloud Android y Windows 1.0.3 Beta

## Nuevos contenidos
- Interfaz de actualización adaptable al ancho y al tamaño del texto, con tarjetas de versión y estado.

## Bugs y correcciones
- Los títulos de actualización aprovechan el ancho disponible y ya no compiten con otros controles.
- Notas de versión completas y seleccionables en un contenedor de scroll independiente, con acciones fijas.
- Confirmación explícita para descargar y abrir el instalador, sin alterar la verificación del paquete.

## Retoques a elementos actuales
- Jerarquía visual de versiones, estado, progreso y controles de actualización en Android y Windows.
- Se conservan la configuración automática, los avisos de versiones, los idiomas y los temas.

Windows: el instalador MSI no dispone de una firma Authenticode comercial; la aplicación conserva la verificación del paquete y no lo ejecuta automáticamente si la firma no es válida. La instalación manual sigue siendo posible.

Validación: 151 pruebas JVM aprobadas (incluidas las tres de distribución adaptable), Android release compilado y comprobación visual Compose en 360×740, 1024×660, 620×420 con texto 175% y diálogo al 125%. Las instalaciones físicas requieren prueba del usuario.

Instaladores: APK release 1.0.3/código 6, certificado coincidente con 1.0.2, zipalign y firma verificados; MSI 1.0.3 con el mismo UpgradeCode y dos accesos opcionales independientes. El recurso de versión de escritorio incluido dice 1.0.3.
