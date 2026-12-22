"""Shared helpers for host tests that extract localized Wii U functions.

A legacy flow fixture runs in the Spanish source locale, using the real numeric
catalogue definitions. The dedicated localization_check exercises both locales.
"""
from pathlib import Path
import json,re
ROOT=Path(__file__).resolve().parents[1]
def _entries():
    for line in (ROOT/"localization_catalog.inc").read_text(encoding="utf8").splitlines()[1:]:
        match=re.fullmatch(r"CC_ITEM\((\w+), (\d+), (.*)\)",line)
        assert match,line
        es,en=json.loads("["+match.group(3)+"]")
        yield es,en,match.group(1)
IDS={es:id for es,en,id in _entries()}
EN={es:en for es,en,id in _entries()}
def tx(es):
    return IDS[es]
def spanish_c(source):
    header=(ROOT/"localization.h").as_posix()
    catalog=(ROOT/"localization_catalog.inc").as_posix()
    return f"""
#include "{header}"
static const char *const host_source_text[CC_TX_COUNT]={{
    [CC_TX_EMPTY]="",
#define CC_ITEM(id, number, es, en) [id]=es,
#include "{catalog}"
#undef CC_ITEM
}};
const char *cc_source(CcTextId id){{return (unsigned)id<CC_TX_COUNT && host_source_text[id]?host_source_text[id]:"";}}
const char *cc_text(CcTextId id){{return cc_source(id);}}
const char *cc_tr(const char *text){{return text;}}
"""+source
