"""Native locale resolution, real catalogue and preference I/O in isolated host fixture."""
from pathlib import Path
import json, os, re, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
lines=(root/'localization_catalog.inc').read_text(encoding='utf8').splitlines()
entries=[]
for line in lines[1:]:
    match=re.fullmatch(r"CC_ITEM\((\w+), (\d+), (.*)\)",line)
    assert match,line
    key,value=json.loads("["+match.group(3)+"]")
    entries.append((match.group(1),int(match.group(2)),key,value))
pairs=[(k,v) for _,_,k,v in entries]
assert len({name for name,_,_,_ in entries})==len(entries)
ids=[number for _,number,_,_ in entries]
limit=int(re.search(r"CC_TX_COUNT\s*=\s*(\d+)", (root / "localization.h").read_text(encoding="utf-8")).group(1))
assert len(set(ids))==len(ids) and all(0 < number < limit for number in ids)
keys=[k for k,v in pairs]
assert keys==sorted(set(keys),key=lambda k:k.encode("utf8"))
fmt=re.compile(r'%(?:[%]|(?:\d+\$)?[-+#0 ]*\d*(?:\.\*|\.\d+)?(?:hh|ll|h|l|z|t|j|L)?[diuoxXfFeEgGaAcspn]|[dmYHM])')
for key,value in pairs:
    assert fmt.findall(key)==fmt.findall(value),(key,value)
assert len(pairs)>1000
with tempfile.TemporaryDirectory() as d:
    d=Path(d);(d/'coreinit').mkdir()
    (d/'coreinit/userconfig.h').write_text(r"""
#include <stdint.h>
typedef int UCHandle;
typedef int UCError;
enum { UC_DATATYPE_UNSIGNED_INT=3, UC_ERROR_OK=0, UC_ERROR_ERROR=-1 };
typedef struct {char name[64];uint32_t dataType;UCError error;uint32_t dataSize;void *data;} UCSysConfig;
UCHandle UCOpen(void);
UCError UCClose(UCHandle);
UCError UCReadSysConfig(UCHandle,uint32_t,UCSysConfig*);
""",encoding="utf8")
    mount=d/'sd';(mount/'wiiu/apps/Cream_Cloud/confi').mkdir(parents=True)
    (d/'check.c').write_text(r"""
#include "localization.h"
#include "coreinit/userconfig.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned system_language=5;
static bool unavailable;
UCHandle UCOpen(void){return unavailable?-1:3;}
UCError UCClose(UCHandle h){assert(h==3);return 0;}
UCError UCReadSysConfig(UCHandle h,uint32_t n,UCSysConfig *s){
    assert(h==3 && n==1 && !strcmp(s->name,"cafe.language"));
    assert(s->dataType==UC_DATATYPE_UNSIGNED_INT && s->dataSize==sizeof(uint32_t));
    *(uint32_t*)s->data=system_language;s->error=UC_ERROR_OK;return UC_ERROR_OK;
}
int main(int argc,char **argv){
    assert(argc==2);
    cc_language_init(argv[1]);
    assert(cc_language_mode()==CC_LANG_SYSTEM && !cc_language_english());
    assert(!strcmp(cc_text(CC_TX_SAVED_GAMES_0481),"Guardados"));
#define CC_ITEM(id,number,es,en) assert((int)id==number && !strcmp(cc_text(id),es) && !strcmp(cc_source(id),es));
#include "localization_catalog.inc"
#undef CC_ITEM

    assert(cc_system_language_supported() && cc_system_language()==CC_LANG_SPANISH);
    assert(cc_language_set(CC_LANG_ENGLISH));
    assert(!strcmp(cc_text_in(CC_TX_LANGUAGE_SELECT_HERE,CC_LANG_SPANISH),"Seleccionar aqu\xC3\xAD"));
    assert(!strcmp(cc_text_in(CC_TX_LANGUAGE_SELECT_HERE,CC_LANG_ENGLISH),"Select here"));
    assert(!strcmp(cc_text_in(CC_TX_LANGUAGE_SELECT_HERE,CC_LANG_SYSTEM),"Seleccionar aqu\xC3\xAD"));
    assert(!strcmp(cc_text(CC_TX_SAVED_GAMES_0481),"Saved games"));
#define CC_ITEM(id,number,es,en) assert((int)id==number && !strcmp(cc_text(id),en) && !strcmp(cc_source(id),es) && !strcmp(cc_tr(es),en));
#include "localization_catalog.inc"
#undef CC_ITEM
    assert(!strcmp(cc_text(CC_TX_EMPTY),"") && !strcmp(cc_text((CcTextId)-1),""));

    assert(!strcmp(cc_text(CC_TX_LAN_CONNECTION_0298),"LAN Connection"));
    char buf[64];snprintf(buf,sizeof(buf),cc_text(CC_TX_PAGE_U_U_U_OF_U_GAMES_0819),1u,2u,4u,8u);
    assert(strstr(buf,"Page") && strstr(buf,"4 of 8"));
    assert(!strcmp(cc_tr("name-of-user-file.zip"),"name-of-user-file.zip"));
    assert(cc_language_set(CC_LANG_SPANISH));
    cc_language_init(argv[1]);assert(cc_language_mode()==CC_LANG_SPANISH);
    assert(cc_language_set(CC_LANG_SYSTEM));
    system_language=1;cc_language_init(argv[1]);assert(cc_language_english());
    system_language=2;cc_language_init(argv[1]);assert(cc_language_english() && !cc_system_language_supported());
    unavailable=true;cc_language_init(NULL);assert(cc_language_english());
    assert(!cc_language_set(CC_LANG_SPANISH) && !cc_language_english());
    assert(!cc_language_set((CcLanguageMode)99));
    return 0;
}
""",encoding="utf8")
    exe='check.exe' if os.name=='nt' else 'check'
    if shutil.which('cl'):
        cmd=['cl','/nologo','/std:c11','/experimental:c11atomics','/utf-8','/D__WIIU__',f'/I{d}',f'/I{root}','check.c',str(root/'localization.c')]
    else:
        cmd=['cc','-std=c11','-D__WIIU__','-I',str(d),'-I',str(root),'check.c',str(root/'localization.c'),'-o',exe]
    subprocess.run(cmd,cwd=d,check=True)
    subprocess.run([str(d/exe),str(mount)],cwd=d,check=True)
ui=(root/'ui.c').read_text(encoding='utf8')
main=(root/'main.c').read_text(encoding='utf8')
assert 'cc_language_init(sd ? WHBGetSdCardMountPath() : NULL);' in main
assert 'index==UI_LANGUAGE_SETTINGS_TILE' in main and 'cc_language_set(mode)' in main
assert 'const unsigned id=proto_settings_order[i]' in ui and 'CC_TX_ROOT_NETWORK_DATA' in ui and 'CC_TX_LANGUAGE_0502' in ui and 'cc_language_caption()' in ui
assert 'shortcut_icon(text)' in ui and 'shortcut_state_resolved(rect,cc_source(id),cc_text(id),focused)' in ui
for file in ("ui.c","main.c","update.c"):
    source=(root/file).read_text(encoding="utf8")
    assert not re.search(r'cc_tr\(\s*"',source),file
assert 'static const CcTextId about_lines[]' in ui and 'CcTextId kind,text' in ui
assert 'CcTextId name;' in (root/'appearance_theme.h').read_text(encoding='utf8')
assert 'CcTextId music_picker_kind_text' in (root/'music_picker.h').read_text(encoding='utf8')
assert 'strcmp(link->status,"Desconectado")' in ui
assert 'CC_TX_CREDIT_PAGES' in ui and 'contains(about_next,x,y)' in ui
print(f"Locale: {len(pairs)} sorted ES/EN keys, format safety, system detection, manual persistence, fallback and controller/touch entry passed.")
