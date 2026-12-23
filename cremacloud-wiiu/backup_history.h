#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>

/* One row identifies an immutable local version by its exact path, not its title.
 * Two unrelated profile backups can have the same visible filename. */
typedef struct {
    char path[600], name[160], summary[160];
    int64_t date;
    uint64_t game, bytes;
} BackupVersion;

static inline int backup_version_compare(const BackupVersion *a,const BackupVersion *b)
{
    if(a->date != b->date) return a->date > b->date ? -1:1;
    return strcmp(a->path,b->path);
}

/* Always retain the newest rows independent of FAT directory order. */
static inline void backup_version_insert(BackupVersion *rows,size_t *count,size_t cap,const BackupVersion *item)
{
    if(!cap) return;
    for(size_t i=0;i<*count;++i)
        if(!strcmp(rows[i].path,item->path)) return;
    size_t pos=0;
    while(pos<*count && backup_version_compare(&rows[pos],item)<0) ++pos;
    if(pos==cap) return;
    if(*count<cap) ++*count;
    memmove(rows+pos+1,rows+pos,(*count-pos-1)*sizeof(*rows));
    rows[pos]=*item;
}
