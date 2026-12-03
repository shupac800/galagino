#include <cassert>
#include <cstdint>
#include <cstdio>
#include "mappy_port.h"
#include "attract_cycle.h"
static uint16_t pixels[224*8+64];
static void rasterGuard() {
  mappy_port_prepare();
  for(int r=0;r<36;++r){
    for(auto &v:pixels)v=0xdead;
    mappy_port_row(r,pixels+32);
    for(unsigned i=0;i<32;++i) assert(pixels[i]==0xdead&&pixels[224*8+32+i]==0xdead);
  }
}
int main(){
 mappy_port_reset();
 assert(mappy_port_pc(0)==0xf504 && mappy_port_pc(1)==0xe000);
 unsigned first=0,second=0; AttractCycle cycle={};
 AttractTile expected{0,1};
 for(unsigned f=0;f<7000;f++){
   mappy_port_frame(0); uint8_t marker=mappy_port_title();
   if(!first && marker) first=f;
   if(attract_cycle_tick(&cycle,&expected,1,&marker) && !second) second=f;
   if(f%60==0) rasterGuard();
 }
 assert(first>=800 && first<=860 && second>=6350&&second<=6399);
 mappy_port_reset(); unsigned playedAudio=0;
 for(unsigned f=0;f<1500;f++){
   unsigned k=(f>=900&&f<910?MAPPY_BUTTON_COIN:0)|(f>=950&&f<970?MAPPY_BUTTON_START:0)|
     (f>=1100&&f<1130?MAPPY_BUTTON_RIGHT:0)|(f>=1175&&f<1210?MAPPY_BUTTON_LEFT:0)|
     (f>=1120&&f<1128?MAPPY_BUTTON_FIRE:0);
   mappy_port_frame(k);
   if(f==915)assert((mappy_port_peek(0x4803)&15)==1);
   if(f==1050)assert((mappy_port_peek(0x4803)&15)==0);
   if(f==1125)assert((mappy_port_peek(0x4804)&15)==2);
   if(f==1200)assert((mappy_port_peek(0x4804)&15)==8);
   uint8_t e,regs[64];mappy_port_audio(regs,&e);
   if(e)for(int i=3;i<64;i+=8) if(regs[i]&15) {playedAudio++;break;}
   if(f%60==0) rasterGuard();
 }
 assert(playedAudio>40);
 printf("PASS: attract boundaries %u and %u; MAME-matched coin/start/left/right; %u frames with active sound voices; renderer guards intact.\n",first,second,playedAudio);
}
