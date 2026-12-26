#pragma once

/* Versión mostrada en Configuración → Acerca de. Mantener sincronizada con
 * CREAM_CLOUD_VERSION en shared/.../ui/SettingsScreen.kt (Android/PC). */
#ifndef CREAM_INTERNAL_BUILD
#define CREAM_CLOUD_VERSION "1.5.0"
#else
#define CREAM_CLOUD_VERSION "1.5.0 Interna 1"
#endif

#define CREAM_APP_DIR "/wiiu/apps/Cream_Cloud"
#define CREAM_SD_DIR "/CreamCloud SD"
#define CREAM_MEDIA_DIR CREAM_SD_DIR "/Multimedia"
#define CREAM_RECEIVED_DIR CREAM_SD_DIR "/Recibidos"
#define CREAM_BACKUP_DIR CREAM_SD_DIR "/Respaldos"
#define CREAM_TEMP_DIR CREAM_SD_DIR "/Temporal"
#define CREAM_CONFIG_DIR CREAM_APP_DIR "/confi"
