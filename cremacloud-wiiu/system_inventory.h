#pragma once
#include "system_inventory_policy.h"

typedef enum { SYS_PANE_CLOSED, SYS_PANE_BACKUPS, SYS_PANE_NAND } SystemPane;
typedef enum { SYS_IDLE, SYS_LOADING, SYS_READY, SYS_MISSING, SYS_DENIED, SYS_FAILED } SystemReadState;
typedef enum { SYS_BACKUP_FILE,SYS_BACKUP_FOLDER,SYS_APP_ARCHIVE,SYS_APP_FOLDER,
    SYS_NAND_USER_ROOT,SYS_NAND_CORE_ROOT,SYS_NAND_FOLDER,SYS_NAND_FILE } SystemEntryKind;
enum { SYSTEM_INVENTORY_MAX=128 };
typedef struct {
    char name[SYS_LABEL_CAP],path[SYS_PATH_CAP];
    uint64_t bytes;
    SystemEntryKind kind;
    bool size_known;
    unsigned selector;
} SystemInventoryEntry;
typedef struct {
    SystemPane pane;
    SystemReadState state;
    char path[SYS_PATH_CAP];
    unsigned count;
    bool partial;
    SystemInventoryEntry entries[SYSTEM_INVENTORY_MAX];
} SystemInventory;

const SystemInventory *system_inventory_view(void);
bool system_inventory_folder(const SystemInventoryEntry *entry);
void system_inventory_open(SystemPane pane,const char *sd_mount);
void system_inventory_close(void);
void system_inventory_shutdown(void);
bool system_inventory_tick(void);
bool system_inventory_enter(unsigned index);
bool system_inventory_up(void);
bool system_inventory_reload(void);
bool system_inventory_sd_stats(uint64_t *bytes);
