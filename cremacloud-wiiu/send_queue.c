#include "file_browser.h"
#include "localization.h"
#include "home_menu.h"
#include "cream_paths.h"
#include "send_queue.h"
#include <coreinit/thread.h>
#include <sys/stat.h>
#include "archive.h"
#include "media.h"

#include <coreinit/time.h>
#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <time.h>

typedef struct {
    LanServer device;
    SendState state;
    unsigned progress;
    unsigned attempts;
    char error[220], offer_id[48];
    LanResumeSend resume;
    bool paused,pause_requested,can_pause,priority;
    uint64_t rank;
    bool yielded,interrupted;
    OSTime started_at,ended_at;
} Destination;

typedef struct {
    unsigned id;
    bool working, all, profile_backup, account_backup, local_copy, media;
    char mount[128], source[600], account_network[16];
    BackupInfo selection;
    SaveExport save;
    SaveExport *games;
    size_t game_count;
    ArchiveProfile profiles[ARCHIVE_PROFILES];
    size_t profile_count, count;
    uint64_t transfer_bytes;
    /* Worker-owned, immutable staged transfer kept across scheduler slices. */
    FILE *stage_file;
    char stage_delete[320],stage_archive[256];
    Destination targets[QUEUE_MAX_TARGETS];
} Batch;

static Batch batches[QUEUE_BATCHES];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static bool started, stopping;
static unsigned sequence;
static uint64_t dispatch_sequence;
static _Atomic unsigned revision;

static Batch *active_batch;
static size_t active_target;

static bool unfinished(SendState state)
{
    return state == QUEUED || state == PACKING || state == UPLOADING || state == RECONNECTING;
}

static bool running(void)
{
    pthread_mutex_lock(&lock);
    bool keep_going = !stopping;
    if (keep_going && active_target < active_batch->count)
        keep_going = !active_batch->targets[active_target].interrupted && active_batch->targets[active_target].state != SEND_CANCELLED;
    else if (keep_going) {
        keep_going = false;
        for (size_t i = 0; i < active_batch->count; ++i)
            keep_going |= unfinished(active_batch->targets[i].state);
    }
    pthread_mutex_unlock(&lock);
    return keep_going;
}

/* Called only between authenticated blocks; retain the open staged payload
 * and its acknowledged offset. Never suspend a live socket mid-request. */
static bool transfer_checkpoint(void)
{
    pthread_mutex_lock(&lock);
    Destination *target=&active_batch->targets[active_target];
    if(!target->can_pause){target->can_pause=true;++revision;}
    /* No socket or unacknowledged block is suspended. Return to the scheduler;
       lan_upload_file retains the confirmed offset and remote session ID. */
    bool preempt=false;
    for(size_t i=0;i<QUEUE_BATCHES&&!preempt;++i)
        for(size_t j=0;j<batches[i].count&&!preempt;++j){
            Destination *other=&batches[i].targets[j];
            preempt=other->state==QUEUED&&!other->paused&&other->rank>target->rank;
        }
    if((preempt||target->pause_requested) && !stopping && !target->interrupted && target->state!=SEND_CANCELLED){
        target->yielded=true;pthread_mutex_unlock(&lock);return false;
    }
    /* No wait under a live send: other queued work must remain runnable. */
    bool ok=!stopping && !target->interrupted && target->state!=SEND_CANCELLED;
    pthread_mutex_unlock(&lock);
    return ok;
}

static void reconnecting(bool active)
{
    pthread_mutex_lock(&lock);
    Destination *target=&active_batch->targets[active_target];
    if(target->state==UPLOADING||target->state==RECONNECTING){
        target->state=active?RECONNECTING:UPLOADING;
        ++revision;
    }
    pthread_mutex_unlock(&lock);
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

static void discard_stage(Batch *b)
{
    if(b->stage_file){fclose(b->stage_file);b->stage_file=NULL;}
    if(b->stage_delete[0]){remove(b->stage_delete);b->stage_delete[0]=0;}
    if(b->stage_archive[0]){remove(b->stage_archive);b->stage_archive[0]=0;}
}
static void process(Batch *batch)
{
    active_batch = batch;
    active_target = batch->count;
    char path[256], tree_path[320], name[160], game[128];
    char stage[224];
    snprintf(stage,sizeof(stage),"%s" CREAM_TEMP_DIR,batch->mount);
    mkdir(stage,0777);
    snprintf(path, sizeof(path), "%s/%llx-%u.zip", stage,
             (unsigned long long)OSGetTime(), batch->id);
    archive_component(game, sizeof(game), batch->save.game);
    if (batch->media) snprintf(name, sizeof(name), "%.159s", batch->save.game);
    else snprintf(name, sizeof(name), batch->local_copy || batch->account_backup ? "%s.zip" : "%s", game);
    FILE *zip = NULL,*tree=NULL,*payload=NULL;
    bool use_tree = !batch->media && !batch->account_backup;
    bool packed = false;
    char archive_detail[180];
    const char *error = "No se pudo crear el ZIP temporal en la SD.";
    uint64_t free_bytes;
    if(batch->stage_file){
        payload=batch->stage_file;packed=true;goto stage_ready;
    }
    bool writes_sd = !*batch->source || batch->selection.count || (!batch->media && !batch->account_backup);
    if (writes_sd && sd_free_space(batch->mount, &free_bytes) && free_bytes < 65536) {
        error = "La SD no tiene espacio para preparar el respaldo.";
    } else if (*batch->source) {
        if (batch->selection.count) {
            packed = backup_repack(NULL,batch->source,path,&batch->selection) && (zip = fopen(path,"rb"));
            if (!packed) remove(path);
        } else packed = (zip = fopen(batch->source,"rb")) != NULL;
        error = batch->media ? "No se pudo leer el archivo de la SD." : "No se pudo leer el respaldo de Recibidos.";
    } else {
        zip = fopen(path, "w+b");
        packed = zip && (batch->account_backup ?
            archive_account(zip, batch->mount, batch->profiles, batch->profile_count, batch->account_network,
                            running, batch->local_copy, &error, archive_detail, sizeof(archive_detail)) :
            batch->game_count ?
            archive_save_many(zip, batch->games, batch->game_count, batch->profile_backup ? batch->profiles : NULL,
                              running, batch->local_copy, &error, archive_detail, sizeof(archive_detail)) :
            archive_save(zip, &batch->save, batch->profiles, batch->profile_count, running, batch->local_copy, &error, archive_detail, sizeof(archive_detail)));
    }
    if (batch->local_copy) {
        if (zip && fclose(zip) != 0) packed = false;
        zip = NULL;
        char destination[360], backup_dir[256];
        snprintf(backup_dir,sizeof(backup_dir),"%s" CREAM_BACKUP_DIR,batch->mount);
        mkdir(backup_dir,0777);
        snprintf(destination,sizeof(destination),"%s/%s",backup_dir,name);
        /* Keep an existing backup intact. */
        FILE *existing = fopen(destination, "rb");
        if (existing) {
            fclose(existing);
            snprintf(destination,sizeof(destination),"%s/%s-%llx.zip",backup_dir,game,(unsigned long long)OSGetTime());
        }
        bool saved = packed && running() && rename(path, destination) == 0;
        if (!saved) remove(path);
        pthread_mutex_lock(&lock);
        Destination *target = &batch->targets[0];
        if (target->state != SEND_CANCELLED || saved) {
            target->state = saved ? SENT : SEND_FAILED;
            target->progress = saved ? 100 : 0;
            ++target->attempts;
            snprintf(target->error, sizeof(target->error), "%s", saved ? "" : error ? error : "No se pudo guardar el ZIP en la SD.");
            ++revision;
        }
        pthread_mutex_unlock(&lock);
        return;
    }
    // Account backups contain console/account metadata, not save-tree paths.
    if (zip && use_tree) {
        if (fclose(zip) != 0) {
            packed = false;
            error = "No se pudo cerrar la copia temporal de la SD.";
        }
        zip = NULL;
    }
    if (packed && use_tree) {
        snprintf(tree_path,sizeof(tree_path),"%s.tree",path);
        const char *source = *batch->source && !batch->selection.count ? batch->source : path;
        struct stat info;
        if (stat(source, &info) == 0 && sd_free_space(batch->mount, &free_bytes) &&
            info.st_size > 0 && (uint64_t)info.st_size > free_bytes) {
            packed = false;
            error = "La SD no tiene espacio para preparar la transferencia.";
        } else {
            tree = fopen(tree_path,"w+b");
            packed = tree && save_tree_from_zip(source,tree,running);
            if (!packed) error = "No se pudo convertir el respaldo de partidas para LAN.";
        }
    }
    payload = use_tree ? tree : zip;
    if (packed && payload && fseek(payload, 0, SEEK_END) == 0) {
        long length = ftell(payload);
        rewind(payload);
        if (length > 0) {
            pthread_mutex_lock(&lock);
            batch->transfer_bytes = (uint64_t)length;
            ++revision;
            pthread_mutex_unlock(&lock);
        }
    }
    if(packed&&payload){
        batch->stage_file=payload;
        if(use_tree)snprintf(batch->stage_delete,sizeof(batch->stage_delete),"%s",tree_path);
        if(!*batch->source||batch->selection.count)snprintf(batch->stage_archive,sizeof(batch->stage_archive),"%s",path);
    }
stage_ready:
    /* Dispatch exactly one destination, then re-evaluate all batches. */
    for (size_t step=0;step<1;++step) {
        pthread_mutex_lock(&lock);
        size_t i=batch->count;
        for(size_t j=0;j<batch->count;++j) {
            Destination *candidate=&batch->targets[j];
            if(candidate->paused || (candidate->state!=QUEUED && candidate->state!=PACKING))continue;
            if(i==batch->count || candidate->state==PACKING)i=j;
            if(candidate->state==PACKING)break;
        }
        if(i==batch->count){pthread_mutex_unlock(&lock);break;}
        Destination *target = &batch->targets[i];
        if (stopping || (target->state != QUEUED && target->state != PACKING)) {
            pthread_mutex_unlock(&lock);
            continue;
        }
        if(!target->yielded)++target->attempts;
        target->yielded=false;
        if(!target->started_at)target->started_at=OSGetSystemTime();
        if (!packed) {
            target->state = SEND_FAILED;
            snprintf(target->error, sizeof(target->error), "%s", error ? error : "No se pudo preparar el ZIP.");
            ++revision;
            pthread_mutex_unlock(&lock);
            continue;
        }
        active_target = i;
        target->state = UPLOADING;target->can_pause=false;
        ++revision;
        pthread_mutex_unlock(&lock);

        char detail[220] = {0};
        bool offered;
        char offer_id[48];
        bool sent = lan_upload_file(&target->device, payload, name, use_tree ? SAVE_TREE_MIME : media_mime(name), progress, running, detail, sizeof(detail), &offered, offer_id, reconnecting, &target->resume,transfer_checkpoint);
        if (sent && !offered) media_record_send_measured(batch->source,name,"LAN",target->device.name[0] ? target->device.name : target->device.host,offered,batch->transfer_bytes,target->started_at?OSTicksToMilliseconds(OSGetSystemTime()-target->started_at):0,target->device.type);
        if (offered) snprintf(detail, sizeof(detail), "Disponible 15 min en Enviar / Recibir del dispositivo.");
        pthread_mutex_lock(&lock);
        if(target->yielded && !target->interrupted && target->state!=SEND_CANCELLED && !sent){
            target->state=QUEUED;target->paused=target->pause_requested;target->can_pause=false;
            ++revision;pthread_mutex_unlock(&lock);break;
        }
        target->paused=target->pause_requested=target->can_pause=false;
        target->ended_at=OSGetSystemTime();
        if ((!target->interrupted && target->state != SEND_CANCELLED) || sent) {
            target->state = offered ? OFFERED : sent ? SENT :
                !strncmp(detail,"HTTP 403",8) && (strstr(detail,"rechaz") || strstr(detail,"deneg")) ? SEND_REJECTED : SEND_FAILED;
            strcpy(target->offer_id,offer_id);
            snprintf(target->error, sizeof(target->error), "%s", detail);
            if (sent) target->progress = 100;
            ++revision;
        }
        pthread_mutex_unlock(&lock);
    }
    if(batch->stage_file)return;
    if (tree) { fclose(tree); remove(tree_path); }
    if (zip) {
        fclose(zip);
    }
    if (!*batch->source || batch->selection.count) remove(path);
}

static Batch *next_batch(void)
{
    Batch *next=NULL;
    uint64_t rank=0;
    for(size_t i=0;i<QUEUE_BATCHES;++i){
        Batch *batch=&batches[i];
        if(!batch->id||batch->working)continue;
        for(size_t j=0;j<batch->count;++j){
            Destination *target=&batch->targets[j];
            if(target->state!=QUEUED||target->paused)continue;
            if(!next||target->rank>rank||(target->rank==rank&&batch->id<next->id)){
                next=batch;rank=target->rank;
            }
        }
    }
    return next;
}

static void *worker(void *unused)
{
    (void)unused;
    OSThread *background_thread=OSGetCurrentThread();
    OSSetThreadAffinity(background_thread,OS_THREAD_ATTRIB_AFFINITY_ANY);
    /* Bulk I/O and packing must not preempt audio or the interactive UI. */
    if(OSGetThreadPriority(background_thread)<23)OSSetThreadPriority(background_thread,23);
    pthread_mutex_lock(&lock);
    while (!stopping) {
        for(size_t i=0;i<QUEUE_BATCHES;++i){
            Batch *b=&batches[i];if(!b->stage_file)continue;
            bool keep=false;for(size_t j=0;j<b->count;++j)keep|=unfinished(b->targets[j].state)||b->targets[j].state==SEND_FAILED;
            if(!keep)discard_stage(b);
        }
        Batch *batch = next_batch();
        if (!batch) {
            pthread_cond_wait(&wake, &lock);
            continue;
        }

        batch->working = true;
        size_t selected=batch->count;
        for(size_t i=0;i<batch->count;++i)
            if(batch->targets[i].state==QUEUED&&!batch->targets[i].paused&&
               (selected==batch->count||batch->targets[i].rank>batch->targets[selected].rank))selected=i;
        if(selected<batch->count){
            batch->targets[selected].state=PACKING;
            if(!batch->targets[selected].started_at)batch->targets[selected].started_at=OSGetSystemTime();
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
    if (slot) home_menu_protect();
    if (!slot || (!started && pthread_create(&thread, NULL, worker, NULL) != 0)) {
        *error = slot ? "No se pudo iniciar el envío en segundo plano." : "La cola está llena.";
        return NULL;
    }
    started = true;
    unsigned id = ++sequence;
    discard_stage(slot);free(slot->games);
    memset(slot, 0, sizeof(*slot));
    slot->id = id;
    return slot;
}

static bool add_existing(const char *path, const char *title, const BackupInfo *selection, bool media,
                         const LanServer *targets, size_t count, unsigned checked, const char **error)
{
    const char *dir = NULL;
    if (path) {
        dir = strstr(path, media ? CREAM_MEDIA_DIR "/" : CREAM_RECEIVED_DIR "/");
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

bool send_queue_add_account(const char *mount, const char *title, const uint32_t *account_ids,
                            const char (*account_names)[64], size_t account_count, const char *network_mode,
                            const LanServer *targets, size_t count, unsigned checked,
                            bool local_copy, const char **error)
{
    if (!mount || !*mount) {
        *error = "Inserta la tarjeta SD para respaldar cuentas.";
        return false;
    }
    if (!account_count || !account_ids) {
        *error = "No hay cuentas disponibles.";
        return false;
    }
    if (!local_copy && (!checked || !count)) {
        *error = "Elige al menos un dispositivo.";
        return false;
    }
    pthread_mutex_lock(&lock);
    Batch *slot = claim_slot(error);
    if (!slot) {
        pthread_mutex_unlock(&lock);
        return false;
    }
    slot->account_backup = true;
    slot->local_copy = local_copy;
    snprintf(slot->mount, sizeof(slot->mount), "%s", mount);
    snprintf(slot->account_network, sizeof(slot->account_network), "%s",
             (network_mode && *network_mode) ? network_mode : "both");
    snprintf(slot->save.game, sizeof(slot->save.game), "%s",
             (title && *title) ? title : "Cuenta Wii U");
    for (size_t i = 0; i < account_count && slot->profile_count < ARCHIVE_PROFILES; ++i) {
        ArchiveProfile *entry = &slot->profiles[slot->profile_count++];
        entry->id = account_ids[i];
        snprintf(entry->name, sizeof(entry->name), "%s",
                 (account_names && account_names[i][0]) ? account_names[i] : "Cuenta");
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
    static MediaSendEvent sent[MEDIA_SEND_HISTORY];
    static size_t sent_count;
    static unsigned sent_revision, rendered_sent_revision;
    media_sent_snapshot(sent, &sent_count, &sent_revision);
    bool sent_changed = rendered_sent_revision != sent_revision;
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
                if (state == 1) {
                    const Batch *batch = &batches[i];
                    dest->ended_at=now;
                    media_record_send_measured(batch->source, batch->save.game, "LAN",
                                      dest->device.name[0] ? dest->device.name : dest->device.host, false,
                                      batch->transfer_bytes,dest->started_at?OSTicksToMilliseconds(now-dest->started_at):0,dest->device.type);
                }
                snprintf(dest->error,sizeof(dest->error),"%s",state==1 ? "" : "La oferta venció o el dispositivo se desconectó.");
                ++revision;
            }
        pthread_mutex_unlock(&lock);
    }
#ifdef CREAM_PERF_BASELINE
    pthread_mutex_lock(&lock);
#else
    if ((!sent_changed && view->revision == atomic_load(&revision)) || pthread_mutex_trylock(&lock) != 0) return false;
#endif
    if (!sent_changed && view->revision == revision) {
        pthread_mutex_unlock(&lock);
        return false;
    }
    view->revision = revision;
    rendered_sent_revision = sent_revision;
    view->confirmed_n = view->count = view->pending = view->active = view->sent = view->failed = 0;
    unsigned previous = 0;
    for (size_t n = 0; n < QUEUE_BATCHES; ++n) {
        const Batch *next = NULL;
        for (size_t i = 0; i < QUEUE_BATCHES; ++i)
            if (batches[i].id > previous && (!next || batches[i].id < next->id)) next = &batches[i];
        if (!next) break;
        previous = next->id;
        for (size_t j = 0; j < next->count; ++j) {
            const Destination *d = &next->targets[j];
            if(d->state==SENT)view->confirmed[view->confirmed_n++]=((uint64_t)next->id<<32)|(unsigned)j;
            if (d->state == SENT && !next->local_copy) {
                ++view->sent;
                continue;
            }
            SendRow *row = &view->rows[view->count++];
            *row = (SendRow){.batch = next->id, .target = j, .state = d->state,
                             .progress = d->progress, .attempts = d->attempts, .bytes = next->transfer_bytes,
                             .interrupted=d->interrupted,.paused=d->paused,.pause_requested=d->pause_requested,.can_pause=d->state==QUEUED||d->can_pause,.priority=d->priority,
                             .elapsed_ms=d->started_at?OSTicksToMilliseconds((d->ended_at?d->ended_at:OSGetSystemTime())-d->started_at):0};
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
            else if (d->state == PACKING || d->state == UPLOADING || d->state == RECONNECTING) ++view->active;
            else if (d->state == SENT) ++view->sent;
            else if (d->state == SEND_FAILED) ++view->failed;
        }
    }
    /* Stable active/priority order across batches; leave completed history in
       original order. Never key selection or control by the display position. */
    for(size_t i=1;i<view->count;++i){
        SendRow current=view->rows[i];size_t j=i;
        if(!unfinished(current.state))continue;
        const Batch *b=NULL;for(size_t k=0;k<QUEUE_BATCHES;++k)if(batches[k].id==current.batch)b=&batches[k];
        if(!b)continue;
        while(j){
            const SendRow *prev=&view->rows[j-1];
            if(unfinished(prev->state)){
                const Batch *pb=NULL;for(size_t k=0;k<QUEUE_BATCHES;++k)if(batches[k].id==prev->batch)pb=&batches[k];
                const unsigned a=current.state!=QUEUED?2u:current.paused?0u:1u;
                const unsigned z=prev->state!=QUEUED?2u:prev->paused?0u:1u;
                if(!pb||a<z||(a==z&&b->targets[current.target].rank<=pb->targets[prev->target].rank))break;
            }
            view->rows[j]=*prev;--j;
        }
        view->rows[j]=current;
    }
    for (size_t i = 0; i < sent_count; ++i) {
        const MediaSendEvent *event = &sent[i];
        SendRow *row = &view->rows[view->count++];
        *row = (SendRow){.state = SENT, .progress = 100,.bytes=event->bytes,.elapsed_ms=event->elapsed_ms};
        snprintf(row->game, sizeof(row->game), "%.95s", event->name);
        snprintf(row->device, sizeof(row->device), "%.79s", event->destination);
        snprintf(row->type, sizeof(row->type), "%s", event->device_type[0]?event->device_type:event->channel);
        time_t date = event->date;
        struct tm local;
        char formatted[32] = "";
        if (localtime_r(&date, &local)) strftime(formatted, sizeof(formatted), "%d/%m/%Y %H:%M", &local);
        snprintf(row->scope, sizeof(row->scope), "%s · %s", event->channel, formatted);
    }
    pthread_mutex_unlock(&lock);
    return true;
}

bool send_queue_busy(void)
{
    if (pthread_mutex_trylock(&lock) != 0) return true;
    bool busy = next_batch() != NULL;
    for (size_t i = 0; !busy && i < QUEUE_BATCHES; ++i) busy = batches[i].working;
    pthread_mutex_unlock(&lock);
    return busy;
}

static bool retry_failed(unsigned batch,size_t index,unsigned attempt,bool exact)
{
    bool queued = false;
    pthread_mutex_lock(&lock);
    for (size_t i = 0; i < QUEUE_BATCHES; ++i) {
        Batch *b = &batches[i];
        if (b->id != batch || index >= b->count) continue;
        Destination *target = &b->targets[index];
        if (target->state == SEND_FAILED && (!exact || target->attempts==attempt) &&
            (!target->interrupted || (!b->working&&!lan_peer_excluded(&target->device)))) {
            target->interrupted=false;
            home_menu_protect();
            target->state = QUEUED;target->ended_at=0;
            if(!target->resume.id[0])target->progress = 0;
            ++revision;
            pthread_cond_signal(&wake);
            queued = true;
        }
        break;
    }
    pthread_mutex_unlock(&lock);
    return queued;
}

bool send_queue_retry(unsigned batch,size_t index){return retry_failed(batch,index,0,false);}
bool send_queue_retry_attempt(unsigned batch,size_t index,unsigned attempt){return retry_failed(batch,index,attempt,true);}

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

/* Batch ID/target stay stable across queue sorting. A changed operation set
   invalidates confirmation before any peer is modified. Mutex excludes worker. */
static bool send_drop_visit(PeerDropPlan *list,const PeerDropPlan *approved,bool apply){
    const PeerDropPlan *scope=list?list:approved;size_t seen=0;
    for(size_t i=0;i<QUEUE_BATCHES;++i){
        Batch *b=&batches[i];if(!b->id||b->local_copy)continue;
        for(size_t j=0;j<b->count;++j){
            Destination *d=&b->targets[j];
            if(!(unfinished(d->state)||d->state==OFFERED))continue;
            size_t peer=drop_peer_index(scope,d->device.host);if(peer==scope->peers_n)continue;
            if(d->state==OFFERED&&lan_offer_result(d->offer_id)==1)continue;
            const LanServer *shown=&scope->peers[peer];
            if((shown->port&&d->device.port&&shown->port!=d->device.port)||
               (shown->name[0]&&d->device.name[0]&&strcmp(shown->name,d->device.name))||
               (shown->type[0]&&d->device.type[0]&&strcmp(shown->type,d->device.type))){
                if(list)list->ambiguous=true;else return false;
            }
            unsigned kind=d->state==OFFERED?DROP_OFFER:d->state==QUEUED?DROP_QUEUE:d->can_pause?DROP_SEND:DROP_SEND_NO_CHECKPOINT;
            uint64_t key=((uint64_t)b->id<<24)|((uint64_t)j<<16)|(d->attempts&65535u);
            if(list){
                DropPhase phase=d->paused?DP_PAUSED:d->pause_requested?DP_PAUSING:d->state==RECONNECTING?DP_RECONNECT:
                    d->state==PACKING?DP_PACKING:d->state==QUEUED?DP_WAITING:DP_NORMAL;
                /* An offer awaits the other endpoint. No acknowledged transfer percentage exists yet. */
                int pct=d->state==PACKING||d->state==OFFERED?-1:(int)d->progress;
                drop_metrics(drop_append(list,(unsigned)peer,kind,key,b->save.game),pct,
                    d->started_at?OSTicksToMilliseconds((d->ended_at?d->ended_at:OSGetSystemTime())-d->started_at):0,phase);
            }
            else if(!drop_has(approved,(unsigned)peer,kind,key))return false;
            if(apply){d->interrupted=true;d->yielded=false;d->priority=false;
                d->paused=d->pause_requested=d->can_pause=false;
                /* running() interrupts network I/O, but never forget the
                   negotiated ID, verified offset, or staged input. */
                d->state=SEND_FAILED;d->ended_at=OSGetSystemTime();
                snprintf(d->error,sizeof(d->error),"%s",cc_text(CC_TX_DROP_INTERRUPTED));}
            ++seen;
        }
    }
    if(approved){size_t expected=0;for(size_t i=0;i<approved->count;++i)
        if(approved->ops[i].kind==DROP_QUEUE||approved->ops[i].kind==DROP_OFFER||approved->ops[i].kind==DROP_SEND||approved->ops[i].kind==DROP_SEND_NO_CHECKPOINT)++expected;
        return expected==seen;}
    return true;
}
void send_queue_drop_list(PeerDropPlan *scope){pthread_mutex_lock(&lock);send_drop_visit(scope,NULL,false);pthread_mutex_unlock(&lock);}
bool send_queue_drop_apply(const PeerDropPlan *approved){
    pthread_mutex_lock(&lock);
    bool ok=send_drop_visit(NULL,approved,false);
    if(ok){send_drop_visit(NULL,approved,true);++revision;pthread_cond_broadcast(&wake);}
    pthread_mutex_unlock(&lock);return ok;
}
bool send_queue_withdraw(unsigned batch,size_t index,unsigned attempt){
    bool ok=false;
    if(!batch || pthread_mutex_trylock(&lock)!=0)return false;
    for(size_t i=0;i<QUEUE_BATCHES;++i)if(batches[i].id==batch&&index<batches[i].count){
        Destination *t=&batches[i].targets[index];
        if(t->state==OFFERED&&t->attempts==attempt&&lan_withdraw_offer(t->offer_id)){
            t->state=SEND_CANCELLED;t->ended_at=OSGetSystemTime();++revision;ok=true;
        }
        break;
    }
    pthread_mutex_unlock(&lock);return ok;
}
bool send_queue_control(unsigned batch,size_t index,TransferControl action)
{
    bool changed=false;
    pthread_mutex_lock(&lock);
    for(size_t i=0;i<QUEUE_BATCHES;++i){
        Batch *b=&batches[i];
        if(!batch||b->id!=batch||index>=b->count)continue;
        Destination *target=&b->targets[index];
        if(unfinished(target->state)){
            switch(action){
                case TRANSFER_PAUSE:
                    if(!target->paused&&!target->pause_requested &&
                       (target->state==QUEUED||target->can_pause)){
                        target->pause_requested=true;
                        if(target->state==QUEUED)target->paused=true;
                        changed=true;
                    }
                    break;
                case TRANSFER_RESUME:
                    if(target->paused||target->pause_requested){
                        target->pause_requested=false;
                        if(target->state==QUEUED)target->paused=false;
                        changed=true;
                    }
                    break;
                case TRANSFER_CANCEL:
                    target->state=SEND_CANCELLED;
                    target->pause_requested=target->paused=target->can_pause=false;
                    target->ended_at=OSGetSystemTime();changed=true;
                    break;
                case TRANSFER_PRIORITIZE:
                    if(target->state==QUEUED){
                        /* Reprioritization also resumes an explicitly paused target.
                           The previous active job is immediately behind it. */
                        for(size_t k=0;k<QUEUE_BATCHES;++k)for(size_t j=0;j<batches[k].count;++j){
                            Destination *d=&batches[k].targets[j];
                            if(d->state==PACKING||d->state==UPLOADING||d->state==RECONNECTING)
                                d->rank=++dispatch_sequence;
                            d->priority=false;
                        }
                        target->rank=++dispatch_sequence;target->priority=true;
                        target->paused=target->pause_requested=false;changed=true;
                    }
                    break;
            }
        }
        break;
    }
    if(changed){++revision;pthread_cond_broadcast(&wake);}
    pthread_mutex_unlock(&lock);
    return changed;
}
void send_queue_cancel(unsigned batch,size_t index){(void)send_queue_control(batch,index,TRANSFER_CANCEL);}

void send_queue_shutdown(void)
{
    if (!started) return;
    pthread_mutex_lock(&lock);
    stopping = true;
    pthread_cond_broadcast(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    for (size_t i = 0; i < QUEUE_BATCHES; ++i){discard_stage(&batches[i]);free(batches[i].games);}
}

