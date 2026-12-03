#pragma once
#include <esp_attr.h>
#include "touch_press.h"
#ifdef ENABLE_MAPPY
#define TOUCH_IS_MAPPY (machine==MCH_MAPPY)
#else
#define TOUCH_IS_MAPPY false
#endif

// 4-inch portrait UI. Touch shares the LCD SPI bus.
static bool demoWide = false;
static bool demoVolumeDrag = false;
static volatile uint8_t demoVolume = 10;
static int demoAudioScale() {
  // A useful range at the quiet end, while preserving the original maximum.
  static const uint8_t gains[10]={4,6,9,13,18,24,32,42,52,64};
  const unsigned level=constrain(int(demoVolume),1,10);
  return (MASTER_VOLUME*gains[level-1]+32)/64;
}
static void demoSetVolume(int x) {
  const uint8_t level=constrain((x-12)*10/200+1,1,10);
  if(level!=demoVolume) Serial.printf("E32R40T volume level %u/10\n",unsigned(level));
  demoVolume=level;
}
static volatile bool demoSettings = false, demoCalibrating = true;
static bool demoPressed = false, demoMoved = false, demoConsumed = false;
static bool demoDoorFlicked = false;
static uint32_t demoLastSample = 0;
static int demoLogicalRow = -1, demoCalStep = 0;
static int demoRaw[3][2], demoCal[5]; // swap axes, then X low/high and Y low/high
static int demoX0, demoY0, demoX, demoY, demoRawX, demoRawY;
static uint32_t demoTapBegin;
static volatile uint32_t demoStartTime = 0, demoFireTime = 0;
static volatile unsigned char demoGesture = 0;
static volatile unsigned char demoTapDirection = 0;
static volatile uint32_t demoMovePressMs = 0;
static volatile signed char demoLaunch = 0;
// Internal menu restarts retain these settings without touching NVS
// (the factory flash layout can leave incompatible NVS contents).
struct DemoRetained { uint32_t magic; bool wide; int cal[5]; uint8_t volume; };
RTC_NOINIT_ATTR static DemoRetained demoRetained;
static constexpr uint32_t demoMagic=0x47343003;

static const uint8_t demoFont[][5] = {
  {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
  {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
  {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
  {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
  {62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
  {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
  {3,4,120,4,3},{97,81,73,69,67}
};

static uint16_t demoWireColor(uint16_t c) { return (c >> 8) | (c << 8); }

static void demoRect(int x,int y,int w,int h,uint16_t c) {
  c=demoWireColor(c);
  if(demoLogicalRow<0) {
    tft.fillRect(x,y,w,h,c);
    return;
  }
  for(int yy=max(y,demoLogicalRow*8); yy<min(y+h,demoLogicalRow*8+8); ++yy)
    for(int xx=max(x,0); xx<min(x+w,224); ++xx)
      frame_buffer[224*(yy-demoLogicalRow*8)+xx]=c;
}

static void demoText(int x,int y,const char *s,int z,uint16_t c) {
  for(; *s; ++s, x+=6*z) {
    if(*s<'A' || *s>'Z') continue;
    for(int j=0;j<5;++j) {
      const uint8_t col=demoFont[*s-'A'][j];
      for(int k=0;k<7;++k) if(col&(1<<k)) demoRect(x+j*z,y+k*z,z,z,c);
    }
  }
}

static void demoButton(int x,int y,int w,int h,const char *s,bool on=false) {
  const int z=2;
  demoRect(x,y,w,h,on?0x0592:0x1928);
  demoRect(x,y,w,2,on?0x6ff7:0x43b3);
  demoText(x+(w-(int(strlen(s))*6-1)*z)/2,y+(h-7*z)/2,s,z,0xffff);
}

static void demoGear() {
  demoRect(170,0,54,54,0x1030);
  for(int y=-13;y<=13;++y) for(int x=-13;x<=13;++x) {
    const int r=x*x+y*y, ax=abs(x), ay=abs(y);
    if(r>=25 && (r<=93 || (r<=178 && (min(ax,ay)<=2 || abs(ax-ay)<=2))))
      demoRect(206+x,19+y,1,1,0xffdf);
  }
}

static void demoTarget(int &x,int &y) {
  x=demoCalStep==0?16:208; y=demoCalStep==2?248:32;
}

static void demoDrawMenuTile(int row) {
  demoLogicalRow=row;
  if(demoCalibrating) {
    demoText(28,102,"TOUCH SETUP",2,0x7fff);
    demoText(34,130,"TAP EACH CROSS",2,0xffff);
    int x,y; demoTarget(x,y);
    demoRect(x-10,y-1,21,3,0xfde0);
    demoRect(x-1,y-10,3,21,0xfde0);
  } else if(demoSettings) {
    demoText(57,17,"SETTINGS",2,0x7fff);
    demoButton(12,43,200,34,"PIXEL PERFECT",!demoWide);
    demoButton(12,84,200,34,"FIT WIDTH",demoWide);
    demoText(77,132,"VOLUME",2,0xffff);
    const unsigned level=demoVolume;
    for(unsigned i=0;i<10;++i)
      demoRect(13+20*i,153,17,24,i<level ? 0x0592 : 0x1928);
    demoButton(12,194,200,33,"CALIBRATE TOUCH");
    demoButton(12,236,200,35,"BACK");
  } else demoGear();
  demoLogicalRow=-1;
}

static void demoFooter() {
  demoButton(0,450,94,28,"MENU");
  demoButton(100,450,119,28,"START");
  demoButton(225,450,95,28,TOUCH_IS_MAPPY?"DOOR":"FIRE");
}

static void demoLoad() {
  if(esp_reset_reason()==ESP_RST_POWERON || demoRetained.magic!=demoMagic) {
    demoRetained={};
    demoRetained.magic=demoMagic;
    return;
  }
  demoWide=demoRetained.wide;
  if(demoRetained.volume>=1 && demoRetained.volume<=10)
    demoVolume=demoRetained.volume;
  memcpy(demoCal,demoRetained.cal,sizeof(demoCal));
  demoCalibrating=false;
  if(!demoCalibrating &&
     (abs(demoCal[2]-demoCal[1])<800 || abs(demoCal[4]-demoCal[3])<800 ||
      (demoCal[0]!=0 && demoCal[0]!=1))) demoCalibrating=true;
}

static void demoCalibrationTap(int rx,int ry) {
  demoRaw[demoCalStep][0]=rx; demoRaw[demoCalStep][1]=ry;
  if(++demoCalStep<3) return;
  const int swap=abs(demoRaw[1][1]-demoRaw[0][1])>abs(demoRaw[1][0]-demoRaw[0][0]);
  const int x0=demoRaw[0][swap], x1=(demoRaw[1][swap]+demoRaw[2][swap])/2;
  const int y0=(demoRaw[0][!swap]+demoRaw[1][!swap])/2, y1=demoRaw[2][!swap];
  demoCalStep=0;
  if(abs(x1-x0)<800 || abs(y1-y0)<800) return; // retry imprecise taps
  demoCal[0]=swap;
  demoCal[1]=x0; demoCal[2]=x1; demoCal[3]=y0; demoCal[4]=y1;
  memcpy(demoRetained.cal,demoCal,sizeof(demoCal));
  demoCalibrating=false;
  Serial.println("E32R40T touch calibration saved");
}

static void demoRelease(bool inMenu) {
  if(demoConsumed) return;
  if(demoCalibrating) {
    if(millis()-demoTapBegin>=35) demoCalibrationTap(demoRawX,demoRawY);
    return;
  }
  // Other games keep their existing tap-to-fire gesture. Galaga and
  // the menu/footers have already acted on the initial contact.
  if(!inMenu && !MACHINE_IS_GALAGA && !TOUCH_IS_MAPPY && demoY0<445 && !demoMoved
      && millis()-demoTapBegin<400) demoFireTime=millis();
}

static void demoPoll(bool inMenu) {
  int rx,ry;
  if(!tft.readTouch(rx,ry)) {
    if(demoPressed && millis()-demoLastSample<galagino_touch::releaseDebounceMs) return;
    if(demoPressed) demoRelease(inMenu);
    if(demoVolumeDrag) demoRetained.volume=demoVolume;
    demoVolumeDrag=false;
    demoPressed=false;
    demoGesture=0;
    return;
  }
  demoLastSample=millis();
  demoRawX=rx; demoRawY=ry;
  if(!demoCalibrating) {
    const int x=demoCal[0]?ry:rx, y=demoCal[0]?rx:ry;
    demoX=constrain((x-demoCal[1])*192/(demoCal[2]-demoCal[1])+TFT_X_OFFSET+16,0,319);
    demoY=constrain((y-demoCal[3])*216/(demoCal[4]-demoCal[3])+TFT_Y_OFFSET+32,0,479);
  }
  if(!demoPressed) {
    demoX0=demoX; demoY0=demoY;
    demoTapBegin=millis(); demoMoved=false; demoPressed=true; demoConsumed=false; demoDoorFlicked=false;
    const int x=demoX0-TFT_X_OFFSET, y=demoY0-TFT_Y_OFFSET;
    if(inMenu && !demoCalibrating && demoSettings && x>=4 && x<220) {
      if(y>=39 && y<124) {
        demoWide=(y>=81);
        demoRetained.wide=demoWide;
        demoConsumed=true;
        Serial.println(demoWide ? "E32R40T Fit Width" : "E32R40T Pixel Perfect");
      } else if(y>=128 && y<186) {
        demoVolumeDrag=true; demoConsumed=true;
      } else if(y>=190 && y<230) {
        demoCalStep=0; demoCalibrating=true; demoConsumed=true;
      } else if(y>=232 && y<278) {
        demoSettings=false; demoConsumed=true;
      }
    } else if(inMenu && !demoCalibrating && !demoSettings && x>=169 && x<230 && y>=-5 && y<58) {
      demoSettings=true;
      demoConsumed=true;
      Serial.printf("E32R40T settings opened at (%d,%d)\n",demoX0,demoY0);
    } else if(inMenu && !demoCalibrating && !demoSettings && x>=0 && x<224 && y>=0 && y<288) {
      if(MACHINES==4) demoLaunch=1+y/72; else if(MACHINES==3) demoLaunch=1+y/96;
      else if(MACHINES==2 && y>=48 && y<240) demoLaunch=1+(y-48)/96;
      else if(MACHINES>3) demoLaunch=menu_sel;
      demoConsumed=true;
    } else if(!inMenu && !demoCalibrating && demoY0>=445) {
      demoConsumed=true;
      demoTapDirection=0;
      if(demoX0<95) demoRestartNow();
      else if(demoX0<222) {
        cancel_attract_cycle();
        demoStartTime=demoTapBegin;
      } else demoFireTime=demoTapBegin;
    } else if(!inMenu && !demoCalibrating && (MACHINE_IS_GALAGA || TOUCH_IS_MAPPY)) {
      demoMovePressMs=demoTapBegin;
      demoTapDirection=galagino_touch::initialSide(demoX0)<0 ? BUTTON_LEFT : BUTTON_RIGHT;
      if(MACHINE_IS_GALAGA) demoFireTime=demoTapBegin;
    }
  }
  if(demoVolumeDrag) {
    demoSetVolume(demoX-TFT_X_OFFSET);
    return;
  }
  if(demoConsumed || demoCalibrating) return;
  const int dx=demoX-demoX0,dy=demoY-demoY0;
  if(abs(dx)>11 || abs(dy)>11) demoMoved=true;
  if(!inMenu && demoY0<445 && (MACHINE_IS_GALAGA || TOUCH_IS_MAPPY)) {
    unsigned char mask=galagino_touch::dragSide(demoX0,demoX)<0 ? BUTTON_LEFT : BUTTON_RIGHT;
    if(MACHINE_IS_GALAGA && (((millis()-demoTapBegin)/100)&1)) mask|=BUTTON_FIRE;
    if(TOUCH_IS_MAPPY && !demoDoorFlicked && dy < -22){
      demoDoorFlicked=true; demoFireTime=millis();
    }
    demoGesture=mask;
    return;
  }
  if(!inMenu && demoY0<445 && demoMoved) {
    unsigned char mask=0;
    const unsigned char h=BUTTON_LEFT|BUTTON_RIGHT, v=BUTTON_UP|BUTTON_DOWN;
    const int tx=(demoGesture&h)?6:11, ty=(demoGesture&v)?6:11;
    if(abs(dx)>tx && abs(dx)>=abs(dy)) mask|=dx<0?BUTTON_LEFT:BUTTON_RIGHT;
    else if(abs(dy)>ty) mask|=dy<0?BUTTON_UP:BUTTON_DOWN;
    demoGesture=mask;
  }
}

static unsigned char demoButtons(bool inMenu) {
  if(inMenu) {
    const signed char launch=demoLaunch;
    if(!launch) return 0;
    demoLaunch=0;
    menu_sel=launch;
    demoGesture=0;
    demoTapDirection=0;
    demoFireTime=0;
    demoStartTime=0;
    return BUTTON_FIRE;
  }
  const uint32_t now=millis(), started=demoStartTime, fired=demoFireTime;
  const uint32_t elapsed=now-started;
  unsigned char mask=demoGesture;
  const unsigned char tapDirection=demoTapDirection;
  if((MACHINE_IS_GALAGA || TOUCH_IS_MAPPY) && !(mask&(BUTTON_LEFT|BUTTON_RIGHT)) && tapDirection
      && galagino_touch::pulseActive(now,demoMovePressMs)) mask|=tapDirection;
  if(started && elapsed<140) mask|=BUTTON_COIN;
  if(started && elapsed>=480 && elapsed<680) mask|=BUTTON_START;
  const uint32_t fireWindow=(MACHINE_IS_GALAGA || TOUCH_IS_MAPPY) ? galagino_touch::galagaFireMs : 130;
  if(fired && now-fired<fireWindow) mask|=BUTTON_FIRE;
  return mask;
}