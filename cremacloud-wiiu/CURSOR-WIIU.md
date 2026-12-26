# Cursor privado de Wii U

CreamCloud no incorpora recursos originales de Nintendo en las publicaciones. El puntero de respaldo permanece acreditado en licenses.

Para pruebas privadas y sin modificar ningún archivo del sistema:
- Copia una imagen **PNG de un solo cursor, con transparencia** (8–192 px por eje) en `/wiiu/apps/Cream_Cloud/confi/wiimote-original.png` de tu SD; reinicia CreamCloud. El cargador recorta el área visible, estima la punta del dedo y tiñe únicamente los píxeles de color; mantiene los blancos y grises de la textura.
- La textura original de menú indicada por Cuby está archivada en https://www.spriters-resource.com/wii_u/systembios/asset/149187/ ; si se posee de forma autorizada, recortar un único puntero sobre fondo transparente antes de copiar.
- Una compilación **solo para el propietario** puede integrar un PNG externo con `-DCREAM_LOCAL_WII_POINTER=.../referencia.png`; no añadir recursos privados al repositorio, al directorio content ni a las publicaciones. Para un paquete público, volver a configurar explícitamente con `-DCREAM_LOCAL_WII_POINTER=` y recompilar antes de empaquetar.
- Si el PNG es inválido, demasiado grande o no existe, se usa la alternativa incluida sin fallar el arranque.

Referencias de comportamiento: https://github.com/tgomilar/mouse-animations (MIT; efectos Trail y Ripple) y https://github.com/material-components/material-web/blob/main/docs/components/ripple.md (Apache 2.0; estados táctiles). La implementación nativa de CreamCloud es propia, sin dependencias web.


### Agarrar con A+B

Al sujetar una lista con el mando, el índice se recoge, el pulgar se cruza sobre los nudillos y el puño conserva la inclinación y los pliegues del guante que se usa para apuntar. No se mueve ni el punto de entrada de IR ni el origen de la estela en la palma al cambiar de pose. El color se toma del tema activo.

- [Convención del gesto en el menú de Wii (Nintendo)](https://en-americas-support.nintendo.com/app/answers/detail/a_id/1520/).
- Se incluye la pose real `generic_grab.png` de Wii Homebrew Cursors, de drmr, y no el dibujo aproximado anterior. El autor puso estas texturas en el dominio público el 5 de junio de 2010. La fuente, la huella y la declaración se conservan en `licenses/drmr-grab.txt`. No es una textura extraída del sistema Nintendo.
- Si ya tienes una imagen propia de la mano cerrada, puedes poner el PNG individual en `/wiiu/apps/Cream_Cloud/confi/wiimote-grab.png`. Es opcional; sin ese archivo se usa el nuevo dibujo. Se mantienen los límites de la mano normal y se tiñen solo los colores de la textura.
