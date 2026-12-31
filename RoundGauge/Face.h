#pragma once
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "Options.h"

namespace face {
// RGB565 in panel byte order. Rotate clockwise at the drawing boundary.
constexpr uint16_t white = 0xffff, mint = 0xb627;
uint16_t *frame;

inline void box(int x, int y, int w, int h, uint16_t ink) {
  if (x < 0 || y < 0 || x+w > 466 || y+h > 466) return;
  for (int col = x; col < x+w; ++col) {
    auto p = frame + 466*col + 466-y-h;
    for (int i = 0; i < h; ++i) *p++ = ink;
  }
}

// Five columns per capital, seven rows from top to bottom.
constexpr uint8_t letters[][7] = {
  {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{15,16,16,16,16,16,15},
  {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
  {15,16,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
  {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
  {17,27,21,21,17,17,17},{17,25,25,21,19,19,17},{14,17,17,17,17,17,14},
  {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
  {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
  {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
  {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
  {1,1,2,4,8,16,16},{6,9,9,6,0,0,0},
  {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
  {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
  {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
  {14,17,17,15,1,1,14},{0,0,0,31,0,0,0},{0,0,0,0,0,0,31},{0,0,0,0,0,6,6}
};

void label(const char *text, int x, int y, int scale, uint16_t color) {
  int pitch = 7*scale;
  x -= (int(strlen(text))*pitch - 2*scale)/2;
  for (; *text; ++text, x += pitch) {
    if (*text == ' ') continue;
    int index = *text == '/' ? 26 : *text == '*' ? 27 : *text-'A';
    bool lower=*text>='a' && *text<='z';
    if (lower) index=*text-'a';
    if (*text>='0' && *text<='9') index=28+*text-'0';
    if (*text=='-') index=38;
    if (*text=='_') index=39;
    if (*text=='.') index=40;
    if (index < 0 || index > 40) continue;
    for (int row = 0; row < 7; ++row)
      for (int col = 0; col < 5; ++col)
        if (letters[index][row] & (16 >> col))
          box(x+col*scale,y-7*scale/2+(lower ? 2*scale+row*(scale-1) : row*scale),
              scale,lower ? scale-1 : scale,color);
  }
}

// Taper the ends so adjacent digit strokes remain distinct.
void bar(int x, int y, int length, int radius, bool vertical) {
  for (int k = -radius; k <= radius; ++k) {
    int inset = k < 0 ? -k : k;
    int span = length-2*inset;
    if (vertical) box(x+k,y+inset,1,span,white);
    else box(x+inset,y+k,span,1,white);
  }
}

void number(int value, int x, int y, bool small, int places=0) {
  char text[12];
  if (value == gauge::missing) strcpy(text,"--");
  else snprintf(text,sizeof text,"%d",value);
  if (value==gauge::missing) places=0;
  if (places) {
    int a=value<0 ? -value : value;
    snprintf(text,sizeof text,places==2 ? "%s%03d" : "%s%02d",value<0 ? "-" : "",a);
  }
  int count = strlen(text);
  int w = small ? (count > 4 ? 20 : 27) : (count > 4 ? 45 : 63);
  int h = small ? 28 : 69;
  int r = small ? 3 : 8;
  // The digit 1 uses only the right column. Center the actual lit strokes.
  int width = (count-1)*4*r;
  for (int i = 0; i < count; ++i) if (text[i] != '1') width += w;
  if (places) width+=18;
  x -= width/2;
  constexpr int mask[] = {63,6,91,79,102,109,125,7,127,111};
  for (int i = 0; i < count; ++i, x += w+4*r) {
    if (places && i==count-places) { box(x-14,y+h-6,14,14,mint); x+=18; }
    if (text[i] == '1') x -= w;
    int bits = text[i] == '-' ? 64 : mask[text[i]-'0'];
    if (bits & 1)  bar(x+1,y-h,w-1,r,false);
    if (bits & 2)  bar(x+w,y-h+2,h-3,r,true);
    if (bits & 4)  bar(x+w,y+2,h-3,r,true);
    if (bits & 8)  bar(x+1,y+h,w-1,r,false);
    if (bits & 16) bar(x,y+2,h-3,r,true);
    if (bits & 32) bar(x,y-h+2,h-3,r,true);
    if (bits & 64) bar(x+1,y,w-1,r,false);
  }
}

void scale(int value, int page) {
  constexpr int ceiling[] = {8000,200,130,100};
  for (int i = 0; i <= 60; ++i) {
    float a = (140 + i*260.0f/60) * 0.017453293f;
    float dx = cosf(a), dy = sinf(a);
    bool active = value > 0 && value*60 >= i*ceiling[page];
    int length = active ? 13 : (i%5 ? 3 : 8);
    for (int j = 0; j < length; ++j)
      box(231+int(dx*(218-j)),231+int(dy*(218-j)),4,4,active ? mint : white);
  }
}


int pressX=-1, pressY=-1;

void button(const char *text, int x, int y, int width, bool enabled=true, int height=52) {
  if (enabled && pressX>=x-width/2 && pressX<=x+width/2 &&
      pressY>=y-height/2 && pressY<=y+height/2) {
    box(x-width/2,y-height/2,width,height,mint);
    label(text,x,y,strlen(text)>width/21 ? 2 : 3,0);
    return;
  }
  uint16_t color=enabled ? mint : white;
  if (enabled) {
    box(x-width/2,y-height/2,width,2,color);
    box(x-width/2,y+height/2-2,width,2,color);
    box(x-width/2,y-height/2,2,height,color);
    box(x+width/2-2,y-height/2,2,height,color);
  }
  label(text,x,y,strlen(text)>width/21 ? 2 : 3,color);
}

void transition(uint16_t *buffer, bool demo) {
  frame=buffer;
  memset(frame,0,466*466*2);
  label(demo ? "DEMO ON" : "DEMO OFF",233,193,5,mint);
  label("RESTARTING",233,269,3,white);
}

void warning(const gauge::Confirmation &w, uint32_t lastPoint, bool demo) {
  using namespace gauge;
  label(demo ? "DEMO ONLY" : "CLEAR ALL",233,47,3,mint);
  label("ALL EMISSIONS DTCS",233,83,2,white);
  label("LOSE FREEZE FRAMES",233,107,2,white);
  label("RESET READINESS",233,131,2,white);
  label("PARKED / IGNITION ON",233,157,2,white);
  label("ENGINE OFF",233,181,2,mint);

  // The progress bar is above the finger and follows verified contact time.
  uint32_t elapsed=w.holding ? lastPoint-w.started : 0;
  if (elapsed>3000) elapsed=3000;
  box(68,195,330,2,white);
  if (elapsed) box(68,191,330*elapsed/3000,10,mint);
  constexpr int width=holdRight-holdLeft+1, height=holdBottom-holdTop+1;
  box(holdLeft,holdTop,width,height,mint);
  if (!w.holding) box(holdLeft+3,holdTop+3,width-6,height-6,0);
  label(w.holding ? "KEEP HOLDING" : "HOLD 3 SEC",233,257,3,w.holding ? 0 : mint);
  if (w.retry) label(w.waitLift ? "LIFT TO RETRY" : "TRY AGAIN",233,321,2,white);
  box(cancelLeft,cancelTop,cancelWidth,cancelHeight,mint);
  box(cancelLeft+3,cancelTop+3,cancelWidth-6,cancelHeight-6,0);
  label("CANCEL",233,cancelTop+cancelHeight/2,4,mint);
}

void diagnostics(const gauge::Diagnostics &d, unsigned index, bool allow, const char *notice,
                 bool demo, uint32_t elapsed) {
  label("STORED DTCS",233,92,2,white);
  if (demo && d.busy) {
    label("SCANNING CODES",233,176,3,white);
    for (unsigned i=0;i<8;i++)
      box(117+30*i,222,22,10,i<=elapsed/120 ? mint : white);
    return;
  }
  if (d.emptyResult()) {
    label("NO CODES FOUND",233,158,3,white);
  } else if (d.codes.valid && d.codes.count) {
    char text[6];
    gauge::formatCode(d.codes.items[index%d.codes.count],text);
    label(text,233,143,7,white);
    if (d.codes.count>1) {
      char next[20];
      snprintf(next,sizeof next,"NEXT  %u/%u",1+index%d.codes.count,d.codes.count);
      button(next,233,207,244);
    }
  } else {
    label(notice ? notice : d.message,233,159,2,white);
  }
  if (demo) button("DEMO RESET",233,271,274);
  else if (d.codes.valid && d.codes.count) label(notice ? notice : d.message,233,271,2,white);
  if (allow) {
    button("SCAN CODES",150,337,158);
    button("CLEAR",316,337,140);
  } else button("SCAN CODES",233,337,276,d.session && !d.busy);
}

void selection(const gauge::Devices &list,unsigned index,bool confirm) {
  using namespace gauge;
  bool shown=list.complete && !list.failed && index<list.count && index<16;
  confirm=confirm && shown && !list.duplicate[index];
  label("DEMO OFF",233,59,4,mint);
  label(list.failed ? "BLE FAIL" : confirm ? "CHECK NAME" : !list.complete ? "SEARCHING FOR ADAPTER" :
        list.count ? "SELECT ADAPTER" : "NO ADAPTER FOUND",233,105,2,white);
  if (shown) {
    label(list.names[index],233,150,2,white);
    if (confirm) label("CONNECT TO THIS DEVICE",233,203,2,white);
    else {
      button("NEXT",150,210,148);
      if (list.duplicate[index]) label("DUPLICATE",316,210,2,white);
      else button("USE",316,210,148);
    }
  }
  if (confirm) {
    button("BACK",backX,choiceY,choiceWidth,true,choiceHeight);
    button("CONNECT",connectX,choiceY,choiceWidth,true,choiceHeight);
  } else if (list.complete && !list.failed) button("FIND ADAPTER",233,273,286);
  bool down=pressX>=88 && pressX<=378 && pressY>=311 && pressY<=389;
  box(88,311,291,79,mint);
  if (down) box(92,315,283,71,0);
  label("TURN DEMO ON",233,350,3,down ? mint : 0);
}

void draw(uint16_t *buffer, int page, const int values[], const char *status,
          const gauge::Units &u, bool boost, bool demo, const char *pressureStatus,
          const gauge::Diagnostics &d, unsigned index, bool allow, const char *notice, uint32_t elapsed) {
  using namespace gauge;
  frame = buffer;
  memset(frame,0,466*466*2);
  if (page == SETTINGS) {
    label(demo ? "SETTINGS" : "SETTINGS / DEMO OFF",233,100,2,white);
    button(demo ? "TURN DEMO OFF" : "TURN DEMO ON",233,145,316);
    button(boost ? "TURN BOOST OFF" : "TURN BOOST ON",233,224,316);
    button("FIND ADAPTER",233,303,316);
    label("SWIPE LEFT FOR UNITS",233,357,2,white);
  } else if (page == UNITS) {
    label("UNITS",233,112,3,white);
    button(u.mph ? "SPEED MPH" : "SPEED KM/H",233,172,316);
    button(u.fahrenheit ? "TEMP *F" : "TEMP *C",233,248,316);
    button(u.bar ? "BOOST BAR" : "BOOST PSI",233,324,316);
  } else if (page == CODES) diagnostics(d,index,allow,notice,demo,elapsed);
  else if (page == BOOST) {
    int v=values[BOOST];
    label(v==missing ? "BOOST" : v<0 ? "VACUUM" : "BOOST",233,117,3,white);
    number(u.convert(BOOST,v),233,222,false,u.bar ? 2 : 1);
    label(u.bar ? "BAR" : "PSI",233,332,4,white);
    label(pressureStatus,233,365,2,mint);
  } else if (page == QUAD) {
    box(232,92,2,282,mint);
    box(48,232,370,2,mint);
    const char *names[] = {"RPM",u.mph?"MPH":"KM/H",u.fahrenheit?"COOL *F":"COOL *C",u.fahrenheit?"AIR *F":"AIR *C"};
    for (int i = 0; i < 4; ++i) {
      int x = i%2 ? 326 : 140;
      int y = i<2 ? 174 : 292;
      label(names[i],x,y+(i<2 ? -53 : 53),2,white);
      number(u.convert(i,values[i]),x,y,true);
    }
  } else {
    const char *titles[] = {"ENGINE","SPEED","COOLANT","INTAKE AIR"};
    const char *units[] = {"RPM",u.mph?"MPH":"KM/H",u.fahrenheit?"*F":"*C",u.fahrenheit?"*F":"*C"};
    scale(values[page],page);
    label(titles[page],233,119,3,white);
    number(u.convert(page,values[page]),233,232,false);
    label(units[page],233,350,4,white);
  }
  label(page==SETTINGS && demo ? "DEMO ON" : status,233,strlen(status)>18 ? 69 : 59,strlen(status)>12 ? 2 : 3,mint);
  int total=PAGES-(boost?0:1);
  int selected=page-(!boost && page>BOOST ? 1:0);
  for (int i=0;i<total;++i)
    box(225-14*(total-1)+28*i,395,16,6,i==selected ? mint:white);
}
} // namespace face
