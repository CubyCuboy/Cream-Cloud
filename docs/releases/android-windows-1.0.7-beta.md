# CreamCloud Android y Windows 1.0.7 Beta

## Nuevos contenidos
- Cierre voluntario de LAN reconocido entre plataformas; la reconexión requiere una nueva acción explícita, sin impedir los reintentos ante pérdidas involuntarias.

## Bugs y correcciones
- Android respeta el foco de audio: la música del sistema se silencia al salir de la aplicación o cuando otra aplicación toma el audio. Al regresar recupera el estado previo, respetando la pausa del usuario.
- Se distingue una desconexión voluntaria de una pérdida de red, para evitar que Wii U vuelva a conectarse sin permiso.

## Retoques
- Conserva las preferencias, datos, comprobación de paquetes y actualizador de la versión anterior.
- APK firmado con el certificado de la versión anterior; en Windows se abre el MSI verificado con advertencia de archivo sin firma, pendiente del certificado de firma de código.

La instalación en los dispositivos y la interoperabilidad física se comprueban por separado.