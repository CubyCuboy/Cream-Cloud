#include "send_queue.h"
#include <sys/stat.h>
#include "archive.h"
#include "media.h"

#include <coreinit/time.h>
#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>

typedef struct {
    LanServer device;
    SendState state;
    unsigned progress;
    unsigned attempts;
    char error[220], offer_id[48];
} Destination;

typedef struct {
    unsigned id;
    bool working, all, profile_backup, local_copy, media;
    char mount[128], source[600];
    BackupInfo selection;
    SaveExport save;
    SaveExport *games;
    size_t game_count;
    ArchiveProfile profiles[ARCHIVE_PROFILES];
    size_t profile_count, count;
    Destination targets[QUEUE_MAX_TARGETS];
} Batch;

static Batch batches[QUEUE_BATCHES];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static bool started, stopping;
static unsigned sequence;
static _Atomic unsigned revision;

static Batch *active_batch;
static size_t active_target;

static bool unfinished(SendState state)
{
    return state == QUEUED || state == PACKING || state == UPLOADING;
}

static bool running(void)
{
    pthread_mutex_lock(&lock);
    bool keep_going = !stopping;
    if (keep_going && active_target < active_batch->count)
        keep_going = active_batch->targets[active_target].state != SEND_CANCELLED;
    else if (keep_going) {
        keep_going = false;
        for (size_t i = 0; i < active_batch->count; ++i)
            keep_going |= unfinished(active_batch->targets[i].state);
    }
    pthread_mutex_unlock(&lock);
    return keep_going;
}

static void progress(unsigned percent)
{
    pthread_mutex_lock(&lock);
    Destination *target = &active_batch->targets[active_target];
    if (target->state == UPLOADING && target->progress != percent) {
        target->progress = percent;
        ++revision;
    }
    pthread_mutex_unlock(&lock);
}

static void process(Batch *batch)
{
    active_batch = batch;
    active_target = batch->count;
    char path[256], tree_path[320], name[160], game[128];
    char stage[224];
    snprintf(stage,sizeof(stage),"%s/creamcloud-temporal",batch->mount);
    mkdir(stage,0777);
    snprintf(path, sizeof(path), "%s/%llx-%u.zip", stage,
             (unsigned long long)OSGetTime(), batch->id);
    archive_component(game, sizeof(game), batch->save.game);
    if (batch->media) snprintf(name, sizeof(name), "%.159s", batch->save.game);
    else snprintf(name, sizeof(name), batch->local_copy ? "%s.zip" : "%s", game);
    FILE *zip = NULL;
    bool packed = false;
    char archive_detail[180];
    const char *error = "No se pudo crear el ZIP temporal en la SD.";
    if (*batch->source) {
        if (batch->selection.count) {
            packed = backup_repack(NULL,batch->source,path,&batch->selection) && (zip = fopen(path,"rb"));
            if (!packed) remove(path);
        } else packed = (zip = fopen(batch->source,"rb")) != NULL;
        error = batch->media ? "No se pudo leer el archivo de la SD." : "No se pudo leer el respaldo de Recibidos.";
    } else {
        zip = fopen(path, "w+b");
        packed = zip && (batch->game_count ?
        archive_save_many(zip, batch->games, batch->game_count, batch->profile_backup ? batch->profiles : NULL,
                          running, batch->local_copy, &error, archive_detail, sizeof(archive_detail)) :
        archive_save(zip, &batch->save, batch->profiles, batch->profile_count, running, batch->local_copy, &error, archive_detail, sizeof(archive_detail)));
    }
    if (batch->local_copy) {
        if (zip && fclose(zip) != 0) packed = false;
        zip = NULL;
        char destination[300];
        snprintf(destination, sizeof(destination), "%s/%s", batch->mount, name);
        /* Keep an existing backup intact. */
        FILE *existing = fopen(destination, "rb");
        if (existing) {
            fclose(existing);
            snprintf(destination, sizeof(destination), "%s/%s-%llx.zip", batch->mount, game, (unsigned long long)OSGetTime());
        }
        bool saved = packed && running() && rename(path, destination) == 0;
        if (!saved) remove(path);
        pthread_mutex_lock(&lock);
        Destination *target = &batch->targets[0];
        if (target->state != SEND_CANCELLED) {
            target->state = saved ? SENT : SEND_FAILED;
            target->progress = saved ? 100 : 0;
            ++target->attempts;
            snprintf(target->error, sizeof(target->error), "%s", saved ? "" : error ? error : "No se pudo guardar el ZIP en la SD.");
            ++revision;
        }
        pthread_mutex_unlock(&lock);
        return;
    }
    FILE *tree = NULL;
    if (zip && !batch->media) {
        if (fclose(zip) != 0) {
            packed = false;
            error = "No se pudo cerrar la copia temporal de la SD.";
        }
        zip = NULL;
    }
    if (packed && !batch->media) {
        snprintf(tree_path,sizeof(tree_path),"%s.tree",path);
        tree = fopen(tree_path,"w+b");
        const char *source = *batch->source && !batch->selection.count ? batch->source : path;
        packed = tree && save_tree_from_zip(source,tree,running);
        if (!packed) error = "No se pudo preparar la carpeta o supera 256 MiB.";
    }
    for (size_t i = 0; i < batch->count; ++i) {
        pthread_mutex_lock(&lock);
        Destination *target = &batch->targets[i];
        if (stopping || (target->state != QUEUED && target->state != PACKING)) {
            pthread_mutex_unlock(&lock);
            continue;
        }
        ++target->attempts;
        if (!packed) {
            target->state = SEND_FAILED;
            snprintf(target->error, sizeof(target->error), "%s", error ? error : "No se pudo preparar el ZIP.");
            ++revision;
            pthread_mutex_unlock(&lock);
            continue;
        }
        active_target = i;
        target->state = UPLOADING;
        ++revision;
        pthread_mutex_unlock(&lock);

        char detail[220] = {0};
        bool offered;
        char offer_id[48];
        bool sent = lan_upload_file(&target->device, batch->media ? zip : tree, name, batch->media ? media_mime(name) : SAVE_TREE_MIME, progress, running, detail, sizeof(detail), &offered, offer_id);
        if (batch->media && (sent || offered)) media_record_send(batch->source,name,"LAN",target->device.name[0] ? target->device.name : target->device.host,offered);
        if (offered) snprintf(detail, sizeof(detail), "Disponible 15 min en Enviar / Recibir del dispositivo.");
        pthread_mutex_lock(&lock);
        if (target->state != SEND_CANCELLED) {
            target->state = offered ? OFFERED : sent ? SENT :
                !strncmp(detail,"HTTP 403",8) && (strstr(detail,"rechaz") || strstr(detail,"deneg")) ? SEND_REJECTED : SEND_FAILED;
            strcpy(target->offer_id,offer_id);
            snprintf(target->error, sizeof(target->error), "%s", detail);
            if (sent) target->progress = 100;
            ++revision;
        }
        pthread_mutex_unlock(&lock);
    }
    if (tree) { fclose(tree); remove(tree_path); }
    if (zip) {
        fclose(zip);
    }
    if (!*batch->source || batch->selection.count) remove(path);
}

static Batch *next_batch(void)
{
    Batch *next = NULL;
    for (size_t i = 0; i < QUEUE_BATCHES; ++i) {
        Batch *batch = &batches[i];
        if (!batch->id || batch->working || (next && batch->id >= next->id)) continue;
        for (size_t j = 0; j < batch->count; ++j)
            if (batch->targets[j].state == QUEUED) {
                next = batch;
                break;
            }
    }
    return next;
}

static void *worker(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&lock);
    while (!stopping) {
        Batch *batch = next_batch();
        if (!batch) {
            pthread_cond_wait(&wake, &lock);
            continue;
        }

        batch->working = true;
        for (size_t i = 0; i < batch->count; ++i)
            if (batch->targets[i].state == QUEUED) {
                batch->targets[i].state = PACKING;
                break;
            }
        ++revision;
        pthread_mutex_unlock(&lock);
        process(batch);
        pthread_mutex_lock(&lock);
        batch->working = false;
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

static Batch *claim_slot(const char **error)
{
    Batch *slot = NULL;
    for (size_t i = 0; i < QUEUE_BATCHES; ++i) {
        Batch *candidate = &batches[i];
        if (!candidate->id) { slot = candidate; break; }
        bool busy = candidate->working;
        for (size_t j = 0; j < candidate->count; ++j) busy |= unfinished(candidate->targets[j].state);
        if (!busy && (!slot || candidate->id < slot->id)) slot = candidate;
    }
    if (!slot || (!started && pthread_create(&thread, NULL, worker, NULL) != 0)) {
        *error = slot ? "No se pudo iniciar el envío en segundo plano." : "La cola está llena.";
        return NULL;
    }
    started = true;
    unsigned id = ++sequence;
    free(slot->games);
    memset(slot, 0, sizeof(*slot));
    slot->id = id;
    return slot;
}

static bool add_existing(const char *path, const char *title, const BackupInfo *selection, bool media,
                         const LanServer *targets, size_t count, unsigned checked, const char **error)
{
    const char *dir = NULL;
    if (path) {
        dir = strstr(path, media ? "/creamcloud-multimedia/" : "/creamcloud-recibidos/");
        if (media && !dir) dir = strstr(path, "/wiiu/screenshots/");
    }
    if (!dir || !checked || count > QUEUE_MAX_TARGETS || strlen(path) >= sizeof(batches[0].source) ||
        (size_t)(dir-path) >= sizeof(batches[0].mount)) {
        *error = "Selecciona un respaldo y un destino.";
        return false;
    }
    pthread_mutex_lock(&lock);
    Batch *slot = claim_slot(error);
    if (slot) {
        snprintf(slot->mount,sizeof(slot->mount),"%.*s",(int)(dir-path),path);
        strcpy(slot->source,path);
        slot->media = media;
        snprintf(slot->save.game,sizeof(slot->save.game),"%s",title);
        if (selection) slot->selection = *selection;
        for (size_t i = 0; i < count; ++i)
            if (checked & (1u << i)) slot->targets[slot->count++] = (Destination){.device = targets[i]};
        ++revision;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    return slot != NULL;
}

bool send_queue_add_file(const char *path, const char *title, const BackupInfo *selection,
                         const LanServer *targets, size_t count, unsigned checked, const char **error)
{
    return add_existing(path, title, selection, false, targets, count, checked, error);
}

bool send_queue_add_media(const char *path, const char *name, const LanServer *targets,
                          size_t count, unsigned checked, const char **error)
{
    return add_existing(path, name, NULL, true, targets, count, checked, error);
}

bool send_queue_uses_file(const char *path)
{
    pthread_mutex_lock(&lock);
    bool in_use = false;
    for (size_t i = 0; i < QUEUE_BATCHES; ++i) {
        if (!batches[i].id || strcmp(path,batches[i].source)) continue;
        in_use |= batches[i].working;
        for (size_t j = 0; j < batches[i].count; ++j)
            in_use |= unfinished(batches[i].targets[j].state);
    }
    pthread_mutex_unlock(&lock);
    return in_use;
}

bool send_queue_add(const char *mount, size_t game, size_t profile, bool all,
                    const LanServer *targets, size_t count, unsigned checked,
                    const uint8_t *games, const uint8_t *profiles, bool profile_backup,
                    bool local_copy, const char **error)
{
    if (!mount) {
        *error = "Inserta una SD para preparar el ZIP.";
        return false;
    }
    SaveExport save = {0};
    if ((!games && (!saves_export_info(game, &save) || !saves_profile_count())) ||
        (!local_copy && !checked) || count > QUEUE_MAX_TARGETS) {
        *error = "Selecciona un guardado y al menos un destino.";
        return false;
    }
    SaveExport *catalog = NULL;
    size_t game_count = 0;
    if (games || profile_backup) {
        size_t available = profile_backup ? saves_title_count() : saves_game_count();
        catalog = calloc(available, sizeof(*catalog));
        if (!catalog) {
            *error = "No se pudo preparar la lista de juegos.";
            return false;
        }
        for (size_t i = 0; i < available; ++i) {
            if (!profile_backup && !games[i]) continue;
            if (profile_backup ? saves_export_title(i, &catalog[game_count]) :
                                 saves_export_selection(i, &catalog[game_count])) ++game_count;
        }
        if (!game_count) {
            free(catalog);
            *error = "Marca al menos un juego.";
            return false;
        }
        if (!profile_backup) snprintf(save.game, sizeof(save.game), "Respaldo de %u juegos", (unsigned)game_count);
        else {
            uint32_t id;
            const char *name;
            if (!saves_export_profile(profile, &id, &name) || !id) {
                free(catalog);
                *error = "Elige un perfil de usuario.";
                return false;
            }
            snprintf(save.game, sizeof(save.game), "%s", name);
        }
    }
    pthread_mutex_lock(&lock);
    Batch *slot = claim_slot(error);
    if (!slot) {
        pthread_mutex_unlock(&lock);
        free(catalog);
        return false;
    }
    slot->games = catalog;
    slot->game_count = game_count;
    slot->save = save;
    slot->all = all;
    slot->profile_backup = profile_backup;
    slot->local_copy = local_copy;
    slot->count = slot->profile_count = 0;
    snprintf(slot->mount, sizeof(slot->mount), "%s", mount);
    for (size_t i = 0; i < saves_profile_count() && slot->profile_count < ARCHIVE_PROFILES; ++i) {
        if (games || (profile_backup ? i != profile : profiles ? !profiles[i] : !all && i != profile)) continue;
        ArchiveProfile *entry = &slot->profiles[slot->profile_count];
        const char *name;
        if (!saves_export_profile(i, &entry->id, &name)) continue;
        snprintf(entry->name, sizeof(entry->name), "%s", name);
        ++slot->profile_count;
    }
    if (local_copy) {
        slot->targets[0] = (Destination){0};
        snprintf(slot->targets[0].device.name, sizeof(slot->targets[0].device.name), "Tarjeta SD");
        slot->count = 1;
    } else for (size_t i = 0; i < count; ++i)
        if (checked & (1u << i)) slot->targets[slot->count++] = (Destination){.device = targets[i]};
    ++revision;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return true;
}

bool send_queue_snapshot(QueueView *view)
{
    static OSTime next_offer_check;
    OSTime now=OSGetSystemTime();
    if (now>=next_offer_check && pthread_mutex_trylock(&lock)==0) {
        next_offer_check=now+OSMillisecondsToTicks(250);
        for (size_t i=0;i<QUEUE_BATCHES;++i)
            for (size_t j=0;j<batches[i].count;++j) {
                Destination *dest=&batches[i].targets[j];
                if (dest->state!=OFFERED) continue;
                int state=lan_offer_result(dest->offer_id);
                if (!state) continue;
                dest->state=state==1 ? SENT : SEND_FAILED;
                snprintf(dest->error,sizeof(dest->error),"%s",state==1 ? "" : "La oferta venció o el dispositivo se desconectó.");
                ++revision;
            }
        pthread_mutex_unlock(&lock);
    }
#ifdef CREAM_PERF_BASELINE
    pthread_mutex_lock(&lock);
#else
    if (view->revision == atomic_load(&revision) || pthread_mutex_trylock(&lock) != 0) return false;
#endif
    if (view->revision == revision) {
        pthread_mutex_unlock(&lock);
        return false;
    }
    view->revision = revision;
    view->count = view->pending = view->active = view->sent = view->failed = 0;
    unsigned previous = 0;
    for (size_t n = 0; n < QUEUE_BATCHES; ++n) {
        const Batch *next = NULL;
        for (size_t i = 0; i < QUEUE_BATCHES; ++i)
            if (batches[i].id > previous && (!next || batches[i].id < next->id)) next = &batches[i];
        if (!next) break;
        previous = next->id;
        for (size_t j = 0; j < next->count; ++j) {
            const Destination *d = &next->targets[j];
            SendRow *row = &view->rows[view->count++];
            *row = (SendRow){.batch = next->id, .target = j, .state = d->state,
                             .progress = d->progress, .attempts = d->attempts};
            snprintf(row->error, sizeof(row->error), "%s", d->error);
            snprintf(row->game, sizeof(row->game), "%.95s", next->save.game);
            snprintf(row->device, sizeof(row->device), "%s", d->device.name);
            snprintf(row->type,sizeof(row->type),"%.39s",d->device.type);
            snprintf(row->host, sizeof(row->host), "%s", d->device.host);
            row->port = d->device.port;
            if (next->media) snprintf(row->scope, sizeof(row->scope), "Multimedia de la SD");
            else if (*next->source) snprintf(row->scope,sizeof(row->scope),
                next->selection.count ? "%u perfiles de Recibidos" : "ZIP de Recibidos", (unsigned)next->selection.count);
            else if (next->game_count && !next->profile_backup) snprintf(row->scope, sizeof(row->scope), "Todos los perfiles de %u juegos", (unsigned)next->game_count);
            else if (next->all || next->profile_count > 1) snprintf(row->scope, sizeof(row->scope), next->all ? "Todos los perfiles (%u)" : "Perfiles seleccionados (%u)",
                                    (unsigned)next->profile_count);
            else snprintf(row->scope, sizeof(row->scope), "%.71s", next->profiles[0].name);
            if (d->state == QUEUED) ++view->pending;
            else if (d->state == PACKING || d->state == UPLOADING) ++view->active;
            else if (d->state == SENT) ++view->sent;
            else if (d->state == SEND_FAILED) ++view->failed;
        }
    }
    pthread_mutex_unlock(&lock);
    return true;
}

bool send_queue_retry(unsigned batch, size_t index)
{
    bool queued = false;
    pthread_mutex_lock(&lock);
    for (size_t i = 0; i < QUEUE_BATCHES; ++i) {
        Batch *b = &batches[i];
        if (b->id != batch || index >= b->count) continue;
        Destination *target = &b->targets[index];
        if (target->state == SEND_FAILED) {
            target->state = QUEUED;
            target->progress = 0;
            ++revision;
            pthread_cond_signal(&wake);
            queued = true;
        }
        break;
    }
    pthread_mutex_unlock(&lock);
    return queued;
}

static void log_field(FILE *file, const char *value)
{
    while (*value) {
        unsigned char c = *value++;
        fputc(c < 32 || c == 127 ? ' ' : c, file);
    }
}

bool send_queue_save_log(const char *mount, const SendRow *row)
{
    if (!mount || !row) return false;
    char path[256];
    int n = snprintf(path, sizeof(path), "%s/cream-cloud-envios.log", mount);
    if (n < 0 || (size_t)n >= sizeof(path)) return false;
    FILE *file = fopen(path, "a");
    if (!file) return false;
    fprintf(file, "Envío #%u · intento %u · ", row->batch, row->attempts);
    log_field(file, row->game);
    fputs(" → ", file);
    log_field(file, row->device);
    fprintf(file, " (%s:%u) · estado %d · %u%%\n", row->host, row->port, row->state, row->progress);
    log_field(file, row->error);
    fputs("\n\n", file);
    bool ok = !ferror(file);
    return fclose(file) == 0 && ok;
}

void send_queue_cancel(unsigned batch, size_t index)
{
    pthread_mutex_lock(&lock);
    for (size_t i = 0; i < QUEUE_BATCHES; ++i) {
        Batch *b = &batches[i];
        if (b->id != batch || index >= b->count) continue;
        Destination *target = &b->targets[index];
        if (unfinished(target->state)) {
            target->state = SEND_CANCELLED;
            ++revision;
        }
        break;
    }
    pthread_mutex_unlock(&lock);
}

void send_queue_shutdown(void)
{
    if (!started) return;
    pthread_mutex_lock(&lock);
    stopping = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    for (size_t i = 0; i < QUEUE_BATCHES; ++i) free(batches[i].games);
}
