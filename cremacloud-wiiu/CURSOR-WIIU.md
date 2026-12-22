# Cursor privado de Wii U

CreamCloud no incorpora recursos originales de Nintendo en las publicaciones. El puntero de respaldo permanece acreditado en licenses.

Para pruebas privadas y sin modificar ningún archivo del sistema:
- Copia una imagen **PNG de un solo cursor, con transparencia** (8–192 px por eje) en `/wiiu/apps/Cream_Cloud/confi/wiimote-original.png` de tu SD; reinicia CreamCloud. El cargador recorta el área visible, estima la punta del dedo y tiñe únicamente los píxeles de color; mantiene los blancos y grises de la textura.
- La textura original de menú indicada por Cuby está archivada en https://www.spriters-resource.com/wii_u/systembios/asset/149187/ ; si se posee de forma autorizada, recortar un único puntero sobre fondo transparente antes de copiar.
- Una compilación **solo para el propietario** puede integrar un PNG externo con `-DCREAM_LOCAL_WII_POINTER=.../referencia.png`; no añadir recursos privados al repositorio, al directorio content ni a las publicaciones. Para un paquete público, volver a configurar explícitamente con `-DCREAM_LOCAL_WII_POINTER=` y recompilar antes de empaquetar.
- Si el PNG es inválido, demasiado grande o no existe, se usa la alternativa incluida sin fallar el arranque.

Referencias de comportamiento: https://github.com/tgomilar/mouse-animations (MIT; efectos Trail y Ripple) y https://github.com/material-components/material-web/blob/main/docs/components/ripple.md (Apache 2.0; estados táctiles). La implementación nativa de CreamCloud es propia, sin dependencias web.
