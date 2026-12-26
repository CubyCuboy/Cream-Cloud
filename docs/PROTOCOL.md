# Especificación del Protocolo de Sincronización (`v1`)

Este documento define el formato exacto que deben respetar todos los clientes (**Extensión Aroma `.wps`**, **App Wii U `.wuhb`**, **App Windows** y **App Android**) para garantizar interoperabilidad total entre hardware real y Cemu.

---

## 1. Estructura de carpetas de almacenamiento

La raíz dentro del almacenamiento del usuario (**Servidor Local LAN**, Google Drive, WebDAV o FTP) es `/WiiUCloudSync/v1/`:

```text
/WiiUCloudSync/
└── v1/
    ├── index.json                      # Índice opcional de juegos conocidos en la nube
    └── <TITLE_ID>/                     # 16 caracteres hex en mayúsculas (ej. 00050000101C9400)
        ├── slot_1/
        │   ├── save.zip
        │   └── metadata.json
        ├── slot_2/
        │   ├── save.zip
        │   └── metadata.json
        └── slot_3/
            ├── save.zip
            └── metadata.json
```

### Reglas de identificadores
- **`TITLE_ID`:** siempre 16 dígitos hexadecimales en mayúsculas sin guiones (`^[0-9A-F]{16}$`). Corresponde a `<TitleID_High><TitleID_Low>` en el sistema de archivos de Wii U/Cemu (por ejemplo, `00050000` + `101C9400` = `00050000101C9400`).
- **Slots (`1`, `2`, `3`):** cada juego dispone de hasta 3 slots independientes en la nube. Cada slot representa idealmente a un usuario de la consola (identificado por su nombre de perfil Wii U / Mii), pero desde Cemu puede seleccionarse cualquiera de los 3.

---

## 2. Formato normalizado de `save.zip`

Tanto la Wii U real como Cemu almacenan las partidas en:
`.../usr/save/<TitleID_High>/<TitleID_Low>/`

Dentro de esa carpeta existen hasta tres subdirectorios relevantes:
1. `user/<PersistentId>/` — Partida específica del usuario (por ejemplo `80000001` en Cemu, o `80000001`..`8000000C` en Wii U).
2. `common/` — Datos compartidos por todos los perfiles del juego (opcional; algunos juegos no la tienen).
3. `meta/` — Metadatos del guardado (`saveinfo.xml`, icono, etc., opcional).

Para que un guardado de la cuenta `80000002` de Wii U pueda cargarse en la cuenta `80000001` de Cemu (y viceversa) sin conflictos de rutas, **`save.zip` NO guarda el `PersistentId` en la ruta**, sino una estructura normalizada:

```text
save.zip
├── user_data/...       # Contenido exacto de usr/save/<High>/<Low>/user/<PersistentId>/
├── common/...          # (Opcional) Contenido exacto de usr/save/<High>/<Low>/common/
└── meta/...            # (Opcional) Contenido exacto de usr/save/<High>/<Low>/meta/
```

### Reglas de compresión y seguridad
- Usar compresión estándar **DEFLATE** (ZIP compatible con `zlib`/`miniz` en C/C++, `java.util.zip` en Kotlin/Android y `zipfile` en Python).
- **Seguridad contra Zip-Slip:** todo cliente debe rechazar entradas cuyo path sea absoluto (`/`, `C:\`) o contenga `..`.
- **Restauración segura:** antes de sobrescribir la carpeta local de destino, el cliente debe crear una copia preventiva local con marca de tiempo.

---

## 3. Esquema de `metadata.json` (por slot)

Cada slot en la nube contiene su propio archivo `metadata.json`:

```json
{
  "schema_version": 1,
  "title_id": "00050000101C9400",
  "game_name": "The Legend of Zelda: Breath of the Wild",
  "slot": 1,
  "account": {
    "console_user_name": "Guillermo",
    "source_persistent_id": "80000001"
  },
  "payload": {
    "filename": "save.zip",
    "sha256": "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
    "size_bytes": 412890,
    "has_common": false,
    "has_meta": true
  },
  "origin": {
    "device_type": "wiiu_plugin",
    "device_name": "Wii U Sala"
  },
  "updated_at": "2026-11-26T21:45:00Z",
  "revision": 4
}
```

### Descripción de campos clave
- `schema_version`: entero (`1`).
- `title_id`: 16 caracteres hexadecimales en mayúsculas.
- `slot`: entero (`1`, `2` o `3`).
- `account.console_user_name`: nombre visible del perfil de la Wii U (obtenido vía `nn::act` en consola o editable desde Cemu/PC/Android). Sirve para distinguir visualmente los 3 slots.
- `account.source_persistent_id`: ID hexadecimal de 8 caracteres (ej. `80000001`) de donde provino el último guardado. Solo informativo al restaurar.
- `payload.sha256`: hash SHA-256 en minúsculas del archivo `save.zip`. El cliente **debe** verificar este hash tras descargar y antes de tocar el guardado local.
- `origin.device_type`: uno de `wiiu_plugin`, `wiiu_app`, `windows_cemu`, `android_cemu`.
- `updated_at`: fecha/hora UTC en formato ISO-8601 (`YYYY-MM-DDTHH:MM:SSZ`).
- `revision`: contador incremental entero (`>= 1`) para detectar cambios concurrentes.

---

## 4. Estado local y detección de conflictos (`sync_state.json`)

Cada dispositivo mantiene un archivo local `sync_state.json` que recuerda el último hash sincronizado por `(title_id, slot, local_persistent_id)`:

```json
{
  "entries": {
    "00050000101C9400:slot_1:80000001": {
      "last_synced_sha256": "abc123...",
      "last_synced_revision": 4,
      "last_synced_at": "2026-11-26T21:45:00Z"
    }
  }
}
```

Al comparar el estado **local** (`local_sha256`) contra el estado **remoto** (`remote.payload.sha256`) y el último punto común (`last_synced_sha256`):

| Estado local vs último sync | Estado nube vs último sync | Resultado |
|---|---|---|
| Igual | Igual | `up_to_date` (al día) |
| Cambió | Igual | `clean_upload` (subida segura) |
| Igual | Cambió | `clean_download` (descarga segura) |
| Cambió | Cambió | **`conflict`** (pedir confirmación al usuario antes de sobrescribir) |

*Nota:* en la **extensión `.wps` de Aroma**, dado que su función es únicamente respaldo manual rápido mientras juegas, siempre avisa si va a sobrescribir una revisión más nueva o de otro dispositivo, y nunca modifica el guardado local.

---

## 5. Contrato unificado de almacenamiento (`StorageProvider`)

Cualquier proveedor de nube que se agregue en el futuro debe implementar únicamente estas 4 primitivas:

1. `list_titles() / list_slots(title_id)` — Lista carpetas o `metadata.json` remotos.
2. `download_bytes(remote_path)` — Descarga `metadata.json` o `save.zip`.
3. `upload_bytes(remote_path, bytes)` — Sube de forma atómica (o sube `save.zip` primero y `metadata.json` al final para evitar lecturas inconsistentes).
4. `delete_slot(title_id, slot)` — Elimina `save.zip` y `metadata.json` del slot indicado.

> **Orden crítico de subida:** siempre subir primero `save.zip` y actualizar `metadata.json` al final. Así, ningún otro dispositivo leerá metadatos apuntando a un ZIP incompleto.

---

## 6. Protocolo HTTP de Servidor Local LAN (Crema Cloud)

Tanto la app de Windows como la de Android pueden operar como servidor HTTP/1.1 en la red local (puerto TCP por defecto `8765`, descubrimiento UDP opcional en `8766`):

### Endpoints de diagnóstico y prueba de red
- `GET /api/v1/ping` — Devuelve metadatos del nodo (`app`, `protocol_version`, `device_name`, `device_type`, `timestamp`, `status`).
- `POST /api/v1/test-packet` — Recibe un paquete de prueba JSON con `packet_id`, `sender_name`, `sender_device_type`, `message`, `payload_base64`, `payload_size_bytes`, `sha256`, `sent_at`. El servidor valida tamaño y `sha256`, lo registra en memoria y responde `200 OK` con ACK (`status: "ack"`, `verified_sha256`, `received_at`, `server_name`, `server_device_type`).
- `GET /api/v1/test-packets` — Lista los últimos paquetes de prueba recibidos por el servidor.

### Endpoints de `StorageProvider` local
- `GET /api/v1/storage/titles` — Lista `TitleID` disponibles bajo `WiiUCloudSync/v1/`.
- `GET /api/v1/storage/titles/{titleId}/slots` — Lista los slots (`1..3`) existentes para ese título.
- `GET /api/v1/storage/titles/{titleId}/slots/{slot}/{filename}` — Descarga `save.zip` o `metadata.json`.
- `PUT /api/v1/storage/titles/{titleId}/slots/{slot}/{filename}` — Sube `save.zip` o `metadata.json` de forma atómica (archivo temporal + rename).
- `DELETE /api/v1/storage/titles/{titleId}/slots/{slot}` — Elimina el slot completo.

### Descubrimiento UDP LAN
- El cliente envía el datagrama `CREMA_CLOUD_DISCOVER_V1` a `255.255.255.255:8766` (y direcciones broadcast de interfaz).
- Cada servidor activo responde con JSON: `{"app":"Crema Cloud","protocol_version":1,"device_name":"...","device_type":"...","http_port":8765}`.

---

### Prueba LAN desde Wii U

- Inicia el servidor LAN de Cream Cloud en Windows o Android. La Wii U busca al abrir la app y al pulsar **X**. Usa la cruceta para escoger un servidor y **A** para verificarlo.
- La app de Wii U comprueba `/api/v1/ping`, envía `/api/v1/test-packet` con el tipo `wiiu_app` y valida el identificador, el eco y el SHA-256 del ACK. El servidor muestra la Wii U como un dispositivo verificado.
- La Wii U consulta `/api/v1/verify-status` cada 5 segundos mientras la conexión esté activa. **B** cierra la conexión y **+** sale de la app.
- La IPv4 de `sd:/wiiu/apps/Cream_Cloud/confi/host.txt` ofrece un destino manual en el puerto 8765. **Y** permite repetir el envío anterior de `prueba.txt` tras verificar la conexión.

---

## 7. Puente USB ADB (v1)

La app de PC puede actuar como puente entre un dispositivo Android conectado por cable USB y el protocolo HTTP de Crema Cloud. No se requiere internet ni router.

### Comandos adb usados
```text
# Android → PC (el celular ve al servidor de la PC en su propio localhost):
adb reverse tcp:8765 tcp:8765

# PC → Android (la PC ve al servidor del celular en su propio localhost):
adb forward tcp:18765 tcp:8765
```

### Reglas
- El **celular** siempre se conecta a `127.0.0.1:8765` cuando usa el modo cable. Un `adb reverse` reenvía ese puerto al `127.0.0.1:8765` de la **PC**, por lo que **la PC debe tener su servidor local iniciado** para que las pruebas respondan.
- La **PC** se conecta a `127.0.0.1:18765` cuando usa `adb forward` hacia el puerto `8765` del celular (el celular debe tener su servidor iniciado).
- El celular **no puede detectar por sí mismo** el estado del túnel (adición se crea en la PC). La app de Android lo comprueba intentando un `PING` contra `127.0.0.1:8765` al pulsar **Reconectar USB**.
- Los túneles se limpian con `adb -s <serial> reverse --remove-all` y `adb -s <serial> forward --remove-all`.

## 8. Flujo de transferencia de archivos temporal (Prueba)

Mientras no exista la sincronización real de guardados, la app usa un flujo genérico de imágenes/archivos para validar el transporte bidireccional entre dispositivo y servidor.

### Endpoints
- `POST /api/v1/test-files/upload` — Sube un archivo bruto (cabeceras `X-Crema-Filename`, `X-Crema-Mime`, `X-Crema-Sender`, `X-Crema-Device-Type`, `X-Crema-Sha256`).
- `GET /api/v1/test-files/outbox` — Lista los archivos compartidos por el servidor.
- `GET /api/v1/test-files/outbox/{id}` — Descarga un archivo de la outbox del servidor.

### Reglas
- La subida solo está habilitada una vez que el cliente completó Ping + Paquete de prueba (`isConnectionVerified`).
- El servidor verifica SHA-256 y rechaza archivos con hash inválido (`400`).
- Los previews de imágenes se limitan a 1 MB en memoria para evitar OOM; el archivo completo se persiste en disco.
- Los archivos descargados se abren con el visor del sistema (`Desktop.open` en JVM, `Intent.ACTION_VIEW` + FileProvider en Android).

### Aprobación diferida y lectura de calidad LAN

- Mientras un cliente Android o PC mantenga el enlace y consulte estado o bandeja, la oferta privada de Wii U permanece disponible. El plazo de limpieza solo afecta ofertas abandonadas; **desconectar** o **retirar la oferta** sigue siendo explícito. Denegar en el cliente usa `POST /api/v1/test-files/outbox-deny/{id}` con el identificador, SHA-256 y enlace verificado. No es una confirmación de entrega.
- Para una subida que requiere aprobación en Wii U, los clientes compatibles envían `X-Crema-Consent-Id` (32 dígitos hexadecimales aleatorios por transferencia). Después de verificar el contenido, Wii U puede responder `202 {"status":"awaiting_consent"}`. El cliente consulta `GET /api/v1/test-files/consent/{id}` sin reenviar el archivo y sin mantener abierta la petición original. La espera humana no caduca mientras el cliente renueve su solicitud. Si la abandona durante tres minutos, se libera el temporal. `POST` al mismo recurso retira la solicitud. La respuesta final confirma almacenamiento o rechazo: un 202 no equivale a instalación, importación ni aceptación.
- La calidad de LAN en el celular y PC deriva del tiempo de ida y vuelta de `verify-status`, no de dBm ni de barras Wi-Fi del sistema. Un cliente puede comunicar la última muestra válida mediante `X-Crema-Live-Rtt-Ms` en su siguiente consulta; el servidor solo la aplica al equipo ya verificado que hace la consulta. Una medición automática no termina una prueba manual.
- Clientes antiguos que no negocian la aprobación diferida conservan sus propios tiempos de espera; una desconexión real, un cierre explícito o una pérdida prolongada de conectividad no se confunden con una aceptación.
