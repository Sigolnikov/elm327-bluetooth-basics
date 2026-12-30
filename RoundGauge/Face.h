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


void button(const char *text, int x, int y, int width, bool enabled=true) {
  uint16_t color=enabled ? mint : white;
  if (enabled) {
    box(x-width/2,y-26,width,2,color);
    box(x-width/2,y+24,width,2,color);
    box(x-width/2,y-26,2,52,color);
    box(x+width/2-2,y-26,2,52,color);
  }
  label(text,x,y,strlen(text)>width/21 ? 2 : 3,color);
}

void warning(uint32_t progress, bool demo) {
  label(demo ? "DEMO ONLY" : "CLEAR ALL",233,65,3,mint);
  label("ALL EMISSIONS DTCS",233,111,2,white);
  label("LOSE FREEZE FRAMES",233,143,2,white);
  label("RESET READINESS",233,175,2,white);
  label("PARKED / IGNITION ON",233,215,2,mint);
  label("ENGINE OFF",233,245,3,mint);
  button("CANCEL",233,299,262);
  button("HOLD 3 SEC",233,367,248);
  if (progress>3000) progress=3000;
  if (progress) box(113,384,progress*240/3000,6,mint);
}

void diagnostics(const gauge::Diagnostics &d, unsigned index, bool allow, const char *notice) {
  label("STORED DTCS",233,106,2,white);
  if (d.codes.valid && d.codes.count) {
    char text[6];
    gauge::formatCode(d.codes.items[index%d.codes.count],text);
    label(text,233,172,8,white);
    if (d.codes.count>1) {
      char next[20];
      snprintf(next,sizeof next,"NEXT  %u/%u",1+index%d.codes.count,d.codes.count);
      button(next,233,238,244);
    }
  }
  label(notice ? notice : d.message,233,286,2,white);
  button("SCAN",150,337,140,d.session && !d.busy);
  if (allow) button("CLEAR",316,337,140);
}

void selection(const gauge::Devices &list,unsigned index) {
  label("DEMO OFF",233,60,3,mint);
  label(!list.complete ? "SCANNING" : list.count ? "SELECT BLE NAME" : "NONE FOUND",233,106,2,white);
  if (list.count) {
    label(list.names[index],233,162,2,white);
    button("NEXT",150,223,148);
    if (list.duplicate[index]) label("DUPLICATE",316,223,2,white);
    else button("USE",316,223,148);
  }
  button("RESCAN",233,290,286);
  button("DEMO ON",233,355,248);
}

void draw(uint16_t *buffer, int page, const int values[], const char *status,
          const gauge::Units &u, bool boost, bool demo, const char *pressureStatus,
          const gauge::Diagnostics &d, unsigned index, bool allow, const char *notice) {
  using namespace gauge;
  frame = buffer;
  memset(frame,0,466*466*2);
  if (page == SETTINGS) {
    label("SETTINGS",233,100,2,white);
    button(demo ? "DEMO ON" : "DEMO OFF",233,145,280);
    button(boost ? "BOOST ON" : "BOOST OFF",233,210,280);
    label(pressureStatus,233,259,2,white);
    button("ADAPTER",233,303,280);
    label("SWIPE LEFT FOR UNITS",233,357,2,white);
  } else if (page == UNITS) {
    label("UNITS",233,112,3,white);
    button(u.mph ? "SPEED MPH" : "SPEED KM/H",233,172,316);
    button(u.fahrenheit ? "TEMP *F" : "TEMP *C",233,248,316);
    button(u.bar ? "BOOST BAR" : "BOOST PSI",233,324,316);
  } else if (page == CODES) diagnostics(d,index,allow,notice);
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
  label(status,233,59,3,mint);
  int total=PAGES-(boost?0:1);
  int selected=page-(!boost && page>BOOST ? 1:0);
  for (int i=0;i<total;++i)
    box(225-14*(total-1)+28*i,395,16,6,i==selected ? mint:white);
}
} // namespace face
