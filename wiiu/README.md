# Desarrollo Wii U (Aroma)

Esta carpeta alojará los dos módulos nativos para Wii U (arquitectura PowerPC):

- `wiiu/plugin/` — Extensión en segundo plano `.wps` (WUPS).
- `wiiu/app/` — Aplicación independiente `.wuhb` (WUT).

## Dependencias del entorno de compilación

Para compilar ambos binarios se requiere:
- **devkitPPC** + **WUT** (*Wii U Toolchain*).
- **libmocha** (`wiiu-env/libmocha`) para acceso a `storage_mlc:` / `storage_usb:`.
- **WUPS** (`wiiu-env/WiiUPluginSystem`) para el plugin `.wps`.
- **CURLWrapperModule / libcurlwrapper** para HTTPS/TLS en Aroma sin duplicar mbedTLS en cada binario.

### Opción recomendada en Windows (sin ensuciar el sistema)
Usar la imagen oficial de Docker `wiiuenv/devkitppc` (cuando vayamos a la Fase 3 y 4) o instalar devkitPro para Windows (`DEVKITPRO` / `DEVKITPPC`).
