# Arquitectura del Sistema — Crema Cloud

El ecosistema **Crema Cloud** se divide en 3 aplicaciones finales + 1 especificación compartida (`PROTOCOL.md`).

```text
 ┌─────────────────────────┐      ┌─────────────────────────┐
 │   Wii U (Aroma CFW)     │      │   Wii U (Aroma CFW)     │
 │  Extensión .wps (WUPS)  │      │   App Normal .wuhb      │
 │  - Solo en juego activo │      │  - Todos los juegos     │
 │  - Solo Backup manual   │      │  - Up/Down/Del/Overw.   │
 │  - Lee vía libmocha     │      │  - 3 Slots + nn::act    │
 └────────────┬────────────┘      └────────────┬────────────┘
              │                                │
              │  HTTP LAN / HTTPS (CURLWrapper)│
              └───────────────┬────────────────┘
                              ▼
             ┌──────────────────────────────────┐
             │   Destino de Sincronización      │
             │  - Servidor Local LAN (PC/Móvil) │
             │  - Google Drive (Device Flow)    │
             │  - WebDAV / Nextcloud / NAS      │
             │  - FTP / FTPS                    │
             └────────────────┬─────────────────┘
                              ▲
              ┌───────────────┴────────────────┐
              │                                │
 ┌────────────┴────────────┐      ┌────────────┴────────────┐
 │   App Windows (Cemu)    │      │   App Android (Cemu)    │
 │  - Modo Servidor / Cli. │      │  - Modo Servidor / Cli. │
 │  - Auto-detecta mlc01   │      │  - Acceso vía SAF       │
 │  - 3 Slots + conflictos │      │  - 3 Slots + conflictos │
 └─────────────────────────┘      └─────────────────────────┘
```

---

## 1. Extensión de Aroma (`.wps`)

- **Framework:** WUPS (*Wii U Plugin System*) + `WUPSConfigAPI` + `libmocha` + `CURLWrapperModule` (`libcurlwrapper`).
- **Visibilidad estricta:** al abrir el menú de configuración de Aroma (`L + D-Pad Abajo + Minus`), el plugin consulta `OSGetTitleID()`.
  - Si es un título de juego (`(titleId >> 32) == 0x00050000`), habilita la acción **"Respaldar partida actual en la nube"**.
  - En menú principal de Wii U u otras apps del sistema, la opción no está disponible.
- **Seguridad con el juego en ejecución:**
  1. Jamás escribe ni restaura en la NAND mientras hay un juego abierto.
  2. Copia los archivos de `storage_mlc:/usr/save/...` (o `storage_usb:/usr/save/...`) a un área temporal en la tarjeta SD (`sd:/wiiu/cloud_sync/tmp/`).
  3. Empaqueta `save.zip`, calcula SHA-256 y realiza la subida en un hilo secundario usando `libcurlwrapper` para no congelar el juego.
  4. Informa el resultado en pantalla mediante notificaciones de Aroma.

## 2. Aplicación Homebrew de Wii U (`.wuhb`)

- **Framework:** WUT + `libmocha` + `nn::act` + `CURLWrapperModule` + SDL2 / Dear ImGui (o interfaz ligera).
- **Capacidades:**
  - Escanea todos los juegos con guardado en `mlc` y `usb`, extrayendo nombre e icono (`meta.xml` / `iconTex.tga`).
  - Lee las cuentas locales de la consola (`nn::act`) para mostrar los nombres reales de usuario (ej. Slot 1, Slot 2, Slot 3).
  - Permite subir, descargar/restaurar, sobrescribir y borrar cualquier slot en la nube.
  - Mantiene respaldos locales automáticos antes de cada restauración.
  - Incluye asistente de emparejamiento Google Drive (código + QR de Device Flow) y configuración WebDAV/FTP.

## 3. App Multiplataforma Crema Cloud (Windows + Android)

- **Responsabilidades comunes:**
  - **Servidor Local LAN integrado:** tanto Windows/PC como Android pueden activarse como **Servidor Local** (HTTP/1.1 en el puerto `8765` + descubrimiento UDP en `8766`) o conectarse como **Cliente** hacia el otro dispositivo o desde la Wii U, sin depender de internet ni nube externa.
  - Motor de sincronización (implementación exacta de `PROTOCOL.md`).
  - Clientes para **Servidor Local LAN (HTTP)**, Google Drive (`drive.file`), WebDAV y FTP.
  - Interfaz con prueba de red / paquetes de diagnóstico y lista de juegos (por `TitleID` + catálogo local de nombres/iconos), selector de los **3 slots** mostrando el nombre del usuario de Wii U que subió cada partida, fecha y dispositivo de origen.
- **Particularidades de Windows:**
  - Lee `settings.xml` de Cemu para encontrar la ruta `mlc01` automáticamente.
- **Particularidades de Android:**
  - En Android 11+, la ruta por defecto `Android/data/info.cemu.cemu/files/mlc01` está protegida por *Scoped Storage*.
  - La app usará **SAF (`ACTION_OPEN_DOCUMENT_TREE` / `DocumentFile`)** para leer y escribir de forma segura sin requerir root, guiando al usuario a seleccionar su carpeta `mlc01` personalizada de Cemu (o su ruta accesible vía SAF).

---

## 4. Estado actual de la UI (multiplataforma)

La app actual navega así:

1. **Vincular dispositivos** (pantalla inicial): dos tarjetas de tamaño completo — **Local** (cable/servidor) y **Nube** (Google Drive, WebDAV y FTP/FTPS). Aquí se muestra el botón flotante de **Configuración** (⚙).
2. **Local** → submenú con **Por cable (USB)** y **Servidor local (LAN)**.
3. **Por cable (USB)**: tarjeta de guía expandible + tarjeta del túnel ADB (Reconectar USB, túneles Android→PC / PC→Android) + módulo de pruebas reutilizable. La píldora de estado superior indica `CABLE CONECTADO` / `CABLE NO CONECTADO`.
4. **Servidor local (LAN)**: paneles Servidor/Cliente, ambos con el mismo módulo de pruebas reutilizable y guía expandible. Píldora `SERVIDOR OFF/ON`.
5. **Pruebas**: módulo reutilizable `ConnectionTestModule` con pestañas **Automática** (overlay animado con pasos y reintento) y **Avanzada** (ping/paquete manuales). El intercambio de imágenes/archivos se habilita solo tras verificar conexión.
6. **Configuración**: pantalla completa para cambiar el nombre del dispositivo y elegir (opcional) la pantalla de arranque: Menú principal, Nube, o el grupo Local expandible (Por cable USB / Servidor local LAN), persistente entre reinicios.


### Google Drive en Windows y Android

Desde **Configuración → Google Drive** o **Nube → Google Drive**, el usuario puede vincular su cuenta. Android usa el selector de cuentas del sistema y el consentimiento de Google Play Services. Windows abre el navegador predeterminado y recibe la autorización en una dirección local mediante OAuth con PKCE. La vinculación se conserva al reiniciar y se puede retirar en el dispositivo desde cualquiera de las dos pantallas.

Al autorizar el permiso `drive.file`, Cream Cloud busca una carpeta accesible llamada **CreamCloud** en Mi unidad y la crea si hace falta. Desde la app puedes explorar esa carpeta y sus subcarpetas, crear carpetas, abrir o descargar archivos binarios, subirlos, cambiar sus nombres, reemplazar su contenido y enviarlos a la papelera. La transferencia de archivos admite hasta 32 MiB y las acciones disponibles dependen de los permisos de Drive. El permiso `drive.file` limita el listado a elementos accesibles para Cream Cloud. WebDAV y FTP/FTPS aparecen como **Próximamente**.

#### Configuración del proyecto OAuth

- En Google Cloud, habilita **Google Drive API**, configura la pantalla de consentimiento y crea ambos clientes dentro del mismo proyecto. Añade las cuentas de prueba si el proyecto está en modo de prueba.
- **Android** requiere un cliente de tipo Android con el paquete `com.cremacloud`. Para los APK de depuración de Cream Cloud, usa la huella SHA-1 `7F:B4:22:31:17:C3:6C:7F:BC:37:66:89:0A:8F:8D:36:7D:E0:72:2C`. Gradle verifica el certificado antes de firmar. En el equipo original usa `~/.android/debug.keystore`. En otro equipo de compilación, configura `CREMACLOUD_DEBUG_KEYSTORE` con la ruta a una copia privada de ese mismo almacén. Quienes instalan un APK ya firmado usan su certificado incorporado.
- **Windows** requiere un cliente de tipo Aplicación de escritorio. Guarda el JSON en `%LOCALAPPDATA%/CreamCloud/Credenciales/Windows/cliente-oauth.json` en el perfil desde el que se ejecuta la app. Como alternativa, configura juntas las variables `CREMACLOUD_DRIVE_CLIENT_ID` y `CREMACLOUD_DRIVE_CLIENT_SECRET`. La distribución se empaqueta sin el JSON. La aplicación cifra el token de renovación con DPAPI.

[Autorización en Android](https://developers.google.com/identity/authorization/android) · [OAuth para escritorio](https://developers.google.com/identity/protocols/oauth2/native-app) · [Permisos de Google Drive](https://developers.google.com/workspace/drive/api/guides/api-specific-auth)
