# Cream Cloud para Wii U — 0.9 Beta

Instala [Aroma](https://aroma.foryour.cafe/) en Wii U. Copia el WUHB de la publicación a `SD:/wiiu/apps/cremacloud/`. Abre **Cream Cloud** desde el menú. No sobreescribas partidas ni cuentas; conserva una copia previa del ejecutable y los datos.

## Google Drive

La configuración OAuth es opcional: LAN y los archivos locales funcionan sin vincular una cuenta. La edición Wii U **necesita un cliente OAuth propio**, no incluye credenciales de Google ni importa las de Android o Windows. En la aplicación, abre **Ajustes > Preguntas frecuentes** y consulta las guías de Google Drive para instrucciones y solución de errores.

1. Desde un navegador de PC o móvil, entra en [Google Cloud Console](https://console.cloud.google.com/), crea o selecciona un proyecto propio y en APIs y servicios > Biblioteca habilita **Google Drive API**.
2. Configura la pantalla de consentimiento en Google Auth Platform: identificación de la aplicación, correo de soporte y contacto. Para una cuenta personal elige External; si está en Testing, añade tu propia cuenta en Audience > Test users. En Data Access registra únicamente `https://www.googleapis.com/auth/drive.file`, el alcance por archivo que solicita la aplicación. No selecciones acceso a todo Drive.
3. En Clients (Clientes), crea un cliente OAuth de tipo **TVs and Limited Input devices** (TV y dispositivos de entrada limitada), no Escritorio, Android, Web ni una cuenta de servicio. Descarga el JSON en el momento de crear el cliente y conserva el secreto de forma privada. Google puede no volver a mostrarlo completo.
4. Si el JSON descargado contiene `client_id` y `client_secret` directamente o dentro de `installed`, úsalo sin modificarlo. Si debes crear el archivo manualmente, usa el [ejemplo sin secretos](creamcloud-wiiu-oauth.example.json) y reemplaza los marcadores con los valores de ese mismo cliente en un editor privado. Debe ser JSON válido, ocupar menos de 8192 bytes y llamarse exactamente `creamcloud-wiiu-oauth.json` (evita la extensión adicional `.txt`).
5. Con la consola apagada, copia el archivo a **`SD:/wiiu/apps/Cream_Cloud/confi/creamcloud-wiiu-oauth.json`**. Se acepta también junto al ejecutable WUHB/RPX, pero el archivo de `confi` tiene prioridad. Expulsa la SD correctamente y reinicia CreamCloud: el JSON se lee al iniciar y no hay un selector de importación en Wii U.
6. En **Nube > Vincular Google Drive**, espera el QR/código y sigue el enlace de Google que muestra la consola desde el teléfono o PC. Elige tu cuenta, revisa los permisos, consiente si corresponde y vuelve a CreamCloud para comprobar el perfil vinculado.

No publiques el JSON, el secreto, los tokens o archivos de sesión. Para cambiar de cuenta, desvincula desde Nube tras finalizar transferencias. Esto borra la sesión local, no el contenido de Drive. Si deseas retirar el permiso en Google, visita [Conexiones de tu cuenta](https://myaccount.google.com/connections). Si aparece HTTP 403, revisa la cuenta, permisos y propietario del elemento; `drive.file` no permite acceder a todo tu Drive. Si la sesión expira o Google la revoca, vuelve a autorizarla. Un cliente externo en Testing normalmente tiene tokens de actualización con vigencia de siete días.

Documentación oficial de Google: [OAuth para TV y dispositivos de entrada limitada](https://developers.google.com/identity/protocols/oauth2/limited-input-device), [configuración del consentimiento](https://developers.google.com/workspace/guides/configure-oauth-consent), [alcances de Drive](https://developers.google.com/workspace/drive/api/guides/api-specific-auth), [gestión de clientes OAuth y secretos](https://support.google.com/cloud/answer/15549257), [caducidad de los tokens](https://developers.google.com/identity/protocols/oauth2).

## Compilación

Instala devkitPro (devkitPPC, WUT, Wii U tools, CMake, SDL2, SDL2_ttf, libcurl, libpng y dependencias de portlibs). Desde el repositorio, con Python 3:

```sh
python -c 'import wave,array,sys; from pathlib import Path; w=wave.open("shared/src/commonMain/composeResources/files/wiiu_audio/coffee_time.wav","rb"); a=array.array("h",w.readframes(w.getnframes())); a.byteswap() if sys.byteorder=="little" else None; Path("cremacloud-wiiu/content/background.pcm").write_bytes(a.tobytes())'
powerpc-eabi-cmake -S cremacloud-wiiu -B cremacloud-wiiu/build -DCMAKE_BUILD_TYPE=Release -DCREAM_LOCAL_WII_POINTER=
cmake --build cremacloud-wiiu/build
```

El paquete generado es `cremacloud-wiiu/build/Cream_Cloud.wuhb`. Para reproducir vídeo y audio con FFmpeg configura además `-DCREAM_FFMPEG_ROOT=<prefijo-ppc>` y `-DCREAM_FFMPEG_AUDIO=ON`. Consulta [VIDEO-WIIU.md](VIDEO-WIIU.md) y los materiales de fuente y relink de la publicación. El cursor propio redistribuible se usa por defecto; no se incluye la textura privada de Nintendo.

## Pruebas y avisos

Los tests de host en `tests` validan lógica y contratos, no los FPS reales del GamePad. Consulta [ACTUALIZACIONES-WIIU.md](ACTUALIZACIONES-WIIU.md) para las actualizaciones y [LOCALIZACION-WIIU.md](LOCALIZACION-WIIU.md) para idiomas. Los avisos y licencias de las dependencias están en `third_party/`, `licenses/` y `content/`.

```sh
for f in cremacloud-wiiu/tests/*_check.py; do python "$f" || exit; done
```
