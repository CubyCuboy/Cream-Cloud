"""Verify both actual UI entry points, catalogs, notices and credit navigation limits."""
from pathlib import Path
import json, subprocess, sys
R=Path(__file__).resolve().parents[2]
subprocess.run([sys.executable,str(R/"tools/generate_credits.py"),"--check"],check=True)
rows=[l.split("\t") for l in (R/"docs/credits/catalog.tsv").read_text(encoding="utf8").splitlines() if l and not l.startswith("#")]
groups={r[0] for r in rows}
for lang in ("en","es"):
    entries=json.loads((R/f"shared/src/commonMain/composeResources/files/strings/{lang}.json").read_text(encoding="utf8"))
    assert all(entries["credit_group_"+g].strip() for g in groups)
    assert entries["credit_source"] and entries["credit_lobby_changes"]
for author in ("Sheetwise Studio","yema7582","Kevin MacLeod","Josh Comeau","Qvantor","DAEDAL","Taylor Nickens","Quiet Pointer","drmr"):
    assert any(author in r[2] for r in rows),author
native=(R/"cremacloud-wiiu/ui.c").read_text(encoding="utf8")
main=(R/"cremacloud-wiiu/main.c").read_text(encoding="utf8")
kotlin=(R/"shared/src/commonMain/kotlin/com/cremacloud/ui/ConfigScreen.kt").read_text(encoding="utf8")
assert "if (v->settings_page == 8) return CC_CREDITS_COUNT;" in native
assert "draw_source_qr(q.x,q.y,credit_qr.w,entry->url)" in native
assert "contains(about_next,x,y)" in native and "credit_move=page==75" in native
assert "view.settings_selected+1<elements" in main and "UI_CREDIT_SECTION_NEXT" in main
assert "CreamThirdPartyCredits()" in kotlin and "uri.openUri(entry.url)" in kotlin
doc=(R/"docs/THIRD-PARTY-CREDITS.md").read_text(encoding="utf8")
assert "https://creativecommons.org/licenses/by/4.0/" in doc and "YouTube" in doc
for f in ("cremacloud-wiiu/content/third-party-notices/native-notices.txt","shared/src/commonMain/composeResources/files/third_party_notices/notices.txt"):
    notices=(R/f).read_text(encoding="utf8")
    assert "Creative Commons" in notices and "CC-BY-4.0" in notices and "CC0-1.0" in notices and "Josh Comeau" in notices
print("Credits: sources, adaptation notice, localization and navigation checks passed.")
