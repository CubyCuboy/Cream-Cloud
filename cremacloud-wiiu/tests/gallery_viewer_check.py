"""Regression checks for the native Wii U gallery and viewer action geometry."""
from pathlib import Path
from locale_fixture import tx, spanish_c, EN
import re

root=Path(__file__).resolve().parents[1]
ui=(root/"ui.c").read_text(encoding="utf-8")
main=(root/"main.c").read_text(encoding="utf-8")
media=(root/"media.c").read_text(encoding="utf-8")
def body(a,b):
    x=ui.index(a)
    return ui[x:ui.index(b,x)]
def rect(name):
    return tuple(map(int,re.search(rf"\b{name}\s*=\s*\{{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}}",ui).groups()))
def overlap(a,b):
    return a[0]<b[0]+b[2] and b[0]<a[0]+a[2] and a[1]<b[1]+b[3] and b[1]<a[1]+a[3]
def within(a,b):
    return b[0]<=a[0] and b[1]<=a[1] and a[0]+a[2]<=b[0]+b[2] and a[1]+a[3]<=b[1]+b[3]
header=["viewer_info","gallery_max_button"]
for i,name in enumerate(header):
    assert within(rect(name),rect("viewer_header")),name
    assert not any(overlap(rect(name),rect(other)) for other in header[i+1:]),name
photo=rect("viewer_picture")
assert photo[3]>=250 and photo[1]>=rect("viewer_header")[1]+rect("viewer_header")[3]
footer=["viewer_back","viewer_send","viewer_upload","viewer_delete","viewer_pair"]
for i,name in enumerate(footer):
    assert within(rect(name),(0,0,854,480)),name
    assert not overlap(rect(name),photo)
    assert not overlap(rect(name),rect("viewer_data"))
    assert not any(overlap(rect(name),rect(other)) for other in footer[i+1:]),name
assert rect("viewer_pair")[0]>rect("viewer_delete")[0]+rect("viewer_delete")[2]
assert "viewer_zoom" not in ui and "viewer_mark" not in ui
viewer=body("static void draw_gallery_viewer(","static void launcher_card(")
full=body("static void draw_full_gallery(","static void draw_proto_gallery(")
film=body("static void draw_gallery_film(","static void player_pause_glyph(")
grid=body("static void draw_proto_gallery(","static void draw_gallery_viewer(")
assert all("Actualizar" not in f and all(tx(k) not in f for k in ("Actualizar","X  Actualizar","X Actualizar")) for f in (viewer,full,film,grid))
assert "Fluidez:" not in viewer and "video_quality_tier()" not in viewer+full
assert 'gallery_viewer_symbol(info,' in viewer and 'info=gallery_viewer_info()' in viewer
assert "view->media_info?ICON_PHOTO:ICON_INFO" in viewer
assert "gallery_mark_badge(box,marked,view->media_multi)" in grid
assert "gallery_trash_button(viewer_delete)" in viewer
assert f"shortcut_id(viewer_send,{tx('X Enviar')})" in viewer and f"shortcut_id(viewer_upload,{tx('Y Subir')})" in viewer
assert "return UI_MEDIA_INFO;" in ui and "return UI_MEDIA_TRASH;" in ui
assert "gallery_refresh" not in ui and "proto_media_refresh" not in ui
for f in (film,grid,viewer):assert "media_thumbnail(" in f
assert "gallery_clip_picture(" in viewer and "gallery_clip_picture(" in full
assert "defer_clip_picture(" in body("static bool gallery_clip_picture(","static void gallery_metadata(")
assert "if(view->media_info)return UI_NONE;" in ui
assert "return UI_GALLERY_ZOOM;" not in ui and "return UI_GALLERY_PAIR;" in ui
assert 'view.media_detail = true;\n                view.media_info = !view.media_info;' in main

assert 'const uint32_t *image=audio_preview_art(full,&w,&h);' in ui
assert 'if(image)album_blit(art,image,w,h);' in ui
assert 'media_thumbnail(' not in body("static void draw_clip_audio(","static bool clip_audio_ready(")
assert 'if (active || preview_deferred || !media_visible || !media_launch_ready(ms)) return false;' in media
assert 'media_defer_preview(view.gallery && view.media_detail && !view.media_info && video_status()==VIDEO_PLAYING)' in main
art=(root/"prototype_art.inc").read_text(encoding="utf-8")
logo=art.split("proto_logo",1)[1].split("};",1)[0]
colors=[int(c,16) for c in re.findall(r"0x([A-Fa-f0-9]{8})",logo)]
assert len(colors)==119*119
for i in (0,118,118*119,119*119-1):assert (colors[i]&255)==0
assert colors[58*119+60]&255==255
assert any(0<(color&255)<255 for color in colors)
print("Viewer geometry, metadata, thumbnail hooks, no refresh, and transparent Inicio logo passed.")
