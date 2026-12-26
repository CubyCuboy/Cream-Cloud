/* Main-thread preferences and worker-published UTC clock sample. */
static CloudZonePreference drive_zone={CC_ZONE_CONSOLE,CC_ZONE_OFF_ZERO};
static pthread_mutex_t drive_clock_lock=PTHREAD_MUTEX_INITIALIZER;
static struct {int64_t utc;OSTime ticks;bool valid;} drive_clock;
static void drive_clock_observe(int64_t utc)
{
    const OSTime now=OSGetSystemTime();
    pthread_mutex_lock(&drive_clock_lock);
    drive_clock.utc=utc;drive_clock.ticks=now;drive_clock.valid=true;
    pthread_mutex_unlock(&drive_clock_lock);
}
static bool drive_verified_utc(int64_t *utc)
{
    bool valid=false;const OSTime now=OSGetSystemTime();
    pthread_mutex_lock(&drive_clock_lock);
    if(drive_clock.valid&&now>=drive_clock.ticks&&now-drive_clock.ticks<OSSecondsToTicks(86400)){
        *utc=drive_clock.utc+(int64_t)OSTicksToSeconds(now-drive_clock.ticks);valid=true;
    }
    pthread_mutex_unlock(&drive_clock_lock);return valid;
}
static bool drive_console_minutes(int *minutes)
{
    bool known=false;const OSTime now=OSGetSystemTime();
    pthread_mutex_lock(&drive_clock_lock);
    if(drive_clock.valid&&now>=drive_clock.ticks&&now-drive_clock.ticks<OSSecondsToTicks(86400)){
        /* Recompute against wall time so a manual console clock change or a
           DST change since the last HTTP response is taken into account. */
        OSCalendarTime c={0};OSTicksToCalendarTime(OSGetTime(),&c);
        int64_t utc=drive_clock.utc+(int64_t)OSTicksToSeconds(now-drive_clock.ticks);
        known=cloud_console_offset(utc,(CloudCivil){c.tm_year,c.tm_mon+1,c.tm_mday,c.tm_hour,c.tm_min,c.tm_sec},minutes);
    }
    pthread_mutex_unlock(&drive_clock_lock);return known;
}
static bool drive_zone_path(char *out,size_t cap,const char *suffix)
{
    int n=mount_path[0]?snprintf(out,cap,"%s" CREAM_CONFIG_DIR "/cloud-zone.cfg%s",mount_path,suffix):-1;
    return n>0&&(size_t)n<cap;
}
static bool drive_zone_read(const char *suffix,CloudZonePreference *p)
{
    char path[440],line[100],extra;if(!drive_zone_path(path,sizeof(path),suffix))return false;
    FILE *f=fopen(path,"rb");if(!f)return false;CloudZonePreference candidate={0};
    bool ok=fgets(line,sizeof(line),f)&&sscanf(line,"CCZONE1 %u %u %c",&candidate.zone,&candidate.offset,&extra)==2&&
        fgetc(f)==EOF&&cloud_zone_valid(candidate);fclose(f);
    if(ok)*p=candidate;return ok;
}
static void drive_zone_init(void)
{
    drive_zone=cloud_zone_default();
    if(!drive_zone_read("",&drive_zone))drive_zone_read(".previous",&drive_zone);
}
CloudZonePreference drive_timezone(void){return drive_zone;}
bool drive_timezone_set(CloudZonePreference next)
{
    if(!cloud_zone_valid(next))return false;
    drive_zone=next; /* truthful session-only fallback if the SD is unavailable */
    char path[440],temp[440],prev[440];
    if(!drive_zone_path(path,sizeof(path),"")||!drive_zone_path(temp,sizeof(temp),".tmp")||
       !drive_zone_path(prev,sizeof(prev),".previous"))return false;
    FILE *f=fopen(temp,"wb");if(!f)return false;
    bool ok=fprintf(f,"CCZONE1 %u %u\n",next.zone,next.offset)>0;
    if(fclose(f))ok=false;if(!ok){remove(temp);return false;}
    if(rename(temp,path)){
        CloudZonePreference previous;bool moved=false;
        if(drive_zone_read("",&previous)){
            remove(prev);moved=rename(path,prev)==0;
            if(!moved){remove(temp);return false;}
        }else if(remove(path)&&errno!=ENOENT){remove(temp);return false;}
        if(rename(temp,path)){if(moved)rename(prev,path);remove(temp);return false;}
    }
    remove(prev);return true;
}
CloudZoneComparison drive_timezone_comparison(CloudZonePreference p)
{
    OSCalendarTime wall={0};OSTicksToCalendarTime(OSGetTime(),&wall);
    int64_t utc=0;bool verified=drive_verified_utc(&utc);
    return cloud_zone_compare(p,(CloudCivil){wall.tm_year,wall.tm_mon+1,wall.tm_mday,wall.tm_hour,wall.tm_min,wall.tm_sec},verified,utc);
}
void drive_timezone_label(CloudZonePreference p,unsigned locale,char *out,size_t cap)
{
    if(!cap)return;
    if(!cloud_zone_valid(p))p=cloud_zone_default();
    static const CcTextId ids[]={CC_TX_CLOUD_TZ_CONSOLE,CC_TX_UTC_1257,CC_TX_CLOUD_TZ_SANTIAGO,
        CC_TX_CLOUD_TZ_COYHAIQUE,CC_TX_CLOUD_TZ_MAGALLANES,CC_TX_CLOUD_TZ_BUENOS_AIRES,CC_TX_CLOUD_TZ_MEXICO,
        CC_TX_CLOUD_TZ_NEW_YORK,CC_TX_CLOUD_TZ_LOS_ANGELES,CC_TX_CLOUD_TZ_MADRID,CC_TX_CLOUD_TZ_LONDON,
        CC_TX_CLOUD_TZ_TOKYO,CC_TX_CLOUD_TZ_SYDNEY,CC_TX_CLOUD_TZ_FIXED};
    const char *name=cc_text_in(ids[p.zone],(CcLanguageMode)locale);
    if(p.zone==CC_ZONE_FIXED){char offset[10];cloud_offset_text(((int)p.offset-CC_ZONE_OFF_ZERO)*15,offset);
        snprintf(out,cap,"UTC%s",offset);}
    else snprintf(out,cap,"%s",name);
}
const char *drive_timezone_hint(void)
{
    int minutes;
    if(drive_zone.zone==CC_ZONE_CONSOLE)return cc_text(drive_console_minutes(&minutes)?CC_TX_CLOUD_TZ_CONSOLE_HINT:CC_TX_CLOUD_TZ_FALLBACK);
    if(drive_zone.zone==CC_ZONE_FIXED||drive_zone.zone==CC_ZONE_UTC)return cc_text(CC_TX_CLOUD_TZ_FIXED_HINT);
    return cc_text(CC_TX_CLOUD_TZ_REGION_HINT);
}
bool drive_cloud_local_stamp(const char *utc,bool short_form,char out[32])
{
    int minutes=0;bool known=drive_zone.zone==CC_ZONE_CONSOLE&&drive_console_minutes(&minutes);
    return cloud_local_stamp(utc,drive_zone,known,minutes,short_form,out);
}
