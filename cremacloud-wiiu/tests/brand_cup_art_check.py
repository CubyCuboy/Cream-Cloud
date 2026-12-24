"""Actual source Welcome atlas is reused for the HUD cup, not the app tile."""
from pathlib import Path
from PIL import Image
import os, shutil, subprocess, tempfile
root=Path(__file__).resolve().parents[1]
ui=(root/'ui.c').read_text('utf8')
main=(root/'main.c').read_text('utf8')
assert 'rest_brand_cup_draw(out,r,amount' in ui and 'rest_brand_steam(out,cup,fill,ms,tone)' in ui
assert 'brand_cup_alpha(rest_art,x,y)' in ui and 'brand_steam_alpha(rest_art,frame,x,y)' in ui
assert 'SDL_DestroyTexture(rest_brand_steam_layers[output])' in ui
assert 'SDL_DestroyTexture(rest_brand_cups[output].texture)' in ui
assert 'brand_steam_pose(ms,(notch_options&NOTCH_REDUCE_MOTION)!=0)' in ui
assert 'hud_ring_fraction(out,rest_hold_button.x+' in ui # protect smooth arc
assert 'REST_HOLD_MS = 3000, REST_HOLD_AUDIO_DELAY_MS=150' in main
atlas=root.parent/'shared/src/commonMain/composeResources/drawable/welcome_cafe_solid.png'
image=Image.open(atlas).convert('RGBA')
assert image.size==(960,480)
source=r"""
#include "brand_cup_art.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
int main(int argc,char **argv){
  assert(argc==2);
  FILE *file=fopen(argv[1],"rb");assert(file);
  unsigned char *pixels=malloc(960*480*4);assert(pixels);
  assert(fread(pixels,1,960*480*4,file)==960*480*4);fclose(file);
  unsigned body=0,soft=0,outer=0;
  for(unsigned y=0;y<BRAND_CUP_H;++y)for(unsigned x=0;x<BRAND_CUP_W;++x){
    const unsigned a=brand_cup_alpha(pixels,x,y);
    body+=a>=175;soft+=a>0&&a<255;
    if(x<2||x>BRAND_CUP_W-3||y<1||y>BRAND_CUP_H-2)outer+=a>40;
  }
  assert(body>1200&&body<2800&&soft>120&&outer<30);
  // The actual coffee bean and handle-hole are transparent; their surrounding
  // cup and handle remain opaque, not a cloud-shaped icon background.
  assert(brand_cup_alpha(pixels,60-BRAND_CUP_X,81-BRAND_CUP_Y)>220);
  assert(brand_cup_alpha(pixels,70-BRAND_CUP_X,95-BRAND_CUP_Y)<10);
  assert(brand_cup_alpha(pixels,113-BRAND_CUP_X,87-BRAND_CUP_Y)<25);
  unsigned previous=0,first=0,last=0;
  for(unsigned frame=0;frame<BRAND_ATLAS_FRAMES;++frame){
    unsigned total=0;
    for(unsigned y=0;y<BRAND_STEAM_H;++y)for(unsigned x=0;x<BRAND_STEAM_W;++x)
      total+=brand_steam_alpha(pixels,frame,x,y)>100;
    if(frame==0)first=total;
    if(frame==17)last=total;
    if(frame>=3&&frame<=10)assert(total>previous);
    previous=total;
  }
  assert(first<20&&last>300&&last<900);
  for(unsigned ms=0;ms<4400;ms+=11){
    BrandSteamPose pose=brand_steam_pose(ms,false);
    assert(pose.first>=6&&pose.first<=17&&pose.second>=pose.first&&pose.second<=17);
    assert(pose.blend<=255);
  }
  BrandSteamPose begin=brand_steam_pose(0,false),loop=brand_steam_pose(2200,false),still=brand_steam_pose(300,true);
  assert(begin.first==loop.first&&begin.second==loop.second&&begin.blend==loop.blend);
  assert(still.first==17&&still.second==17&&still.blend==0);
  for(unsigned x=0;x<BRAND_CUP_H;++x){
    assert(brand_cup_fill(x,0)==0&&brand_cup_fill(x,100)==255);
    for(unsigned p=1;p<=100;++p)assert(brand_cup_fill(x,p)>=brand_cup_fill(x,p-1));
  }
  free(pixels);
  puts("Shared brand cup, bean/handle cutouts, original steam frames, bounded smooth loop and fixed reduced-motion frame passed.");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);(p/'atlas.rgba').write_bytes(image.tobytes());(p/'test.c').write_text(source,'utf8')
    exe='test.exe' if os.name=='nt' else 'test'
    cmd=['cl','/nologo','/std:c11','/utf-8','/I'+str(root),'test.c'] if shutil.which('cl') else ['cc','-std=c11','-I'+str(root),'test.c','-o',exe]
    subprocess.run(cmd,cwd=p,check=True);subprocess.run([str(p/exe),str(p/'atlas.rgba')],cwd=p,check=True)
