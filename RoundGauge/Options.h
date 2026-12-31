#pragma once
#include "Diagnostics.h"

namespace gauge {
constexpr int adjacent(int page, int step, bool boost) {
  int next = (page + step + PAGES) % PAGES;
  if (next == BOOST && !boost) next = (next + step + PAGES) % PAGES;
  return next;
}

enum Support { Unchecked, Supported, Unsupported };
constexpr Support bitmap(const Reply &reply, bool baro) {
  if (!reply.done || reply.lost) return Unchecked;
  Lines l{reply};
  bool any = false, yes = false;
  while (l.next()) {
    if (l.n != 12 || l.line[0]!='4' || l.line[1]!='1' ||
        l.line[2] != (baro ? '2' : '0') || l.line[3]!='0') return Unchecked;
    uint32_t mask = 0;
    for (int i=4; i<12; ++i) {
      int v = hex(l.line[i]);
      if (v < 0) return Unchecked;
      mask = (mask<<4) | v;
    }
    any = true;
    if (mask & (1u << (32-(baro ? 19 : 11)))) yes = true;
  }
  return yes ? Supported : any ? Unsupported : Unchecked;
}

struct BoostData {
  Sample map, baro;
  Support mapFlag = Unchecked, baroFlag = Unchecked;
  bool received = false;
  constexpr const char *status(uint32_t now) const {
    if (mapFlag == Unsupported) return "MAP UNSUPPORTED";
    if (baroFlag == Unsupported) return "BARO UNSUPPORTED";
    if (!received) return "WAITING FOR DATA";
    if (now-map.when >= 2000 || now-baro.when >= 2000) return "STALE";
    if (map.value == missing) return "MAP MISSING";
    if (baro.value == missing) return "BARO MISSING";
    return pressure(map,baro,now) == missing ? "OUT OF RANGE" : "AVAILABLE";
  }
  constexpr int value(uint32_t now) const {
    return received && mapFlag != Unsupported && baroFlag != Unsupported
           ? pressure(map,baro,now) : missing;
  }
};

constexpr int nearest(int n, int d) {
  return (n < 0 ? n-d/2 : n+d/2)/d;
}

struct Units {
  bool mph = false, fahrenheit = false, bar = false;
  constexpr int convert(int channel, int value) const {
    if (value==missing) return missing;
    if (channel==SPEED && mph) return nearest(value*1000000,1609344);
    if ((channel==COOLANT || channel==INTAKE) && fahrenheit) return nearest(value*9,5)+32;
    // Signed integer hundredths of bar or tenths of psi.
    if (channel==BOOST) return bar ? value : nearest(value*145038,100000);
    return value;
  }
};

struct Screen {
  Sample samples[4];
  BoostData boost;
  Diagnostics diag;
  const char *status = "SEARCHING FOR ADAPTER";
};

// Shared geometry for the confirmation view and its touch targets.
constexpr int backX=136, connectX=330, choiceY=271, choiceWidth=164, choiceHeight=60;
constexpr bool insideChoice(int x,int y,int center){
  return x>=center-choiceWidth/2 && x<center+choiceWidth/2 &&
         y>=choiceY-choiceHeight/2 && y<choiceY+choiceHeight/2;
}

struct Devices {
  char names[16][25] = {};
  bool duplicate[16] = {};
  unsigned count = 0;
  bool complete = false;
  bool failed = false;
};
} // namespace gauge
