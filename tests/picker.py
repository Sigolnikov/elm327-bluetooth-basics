"""Exercise the actual picker worker with a finite fake BLE scanner and queues."""
from pathlib import Path
import tempfile
import subprocess
import sys

root = Path(__file__).resolve().parents[1] / "RoundGauge"
live = (root / "Live.h").read_text()
body = live[live.index("bool requestSearch()"):live.index("bool readCodes(")]
body = body.replace("bool requestSearch()", "constexpr bool requestSearch()")
body = body.replace("void discover(", "constexpr void discover(")
body = body.replace("void pickerLoop()", "constexpr void pickerLoop()")
body = body.replace("uint8_t token;", "uint8_t token=0;")
body = body.replace("NimBLEDevice::getScan()", "getScan()")
src = r'''
#include "Options.h"
using namespace gauge;
struct Name {
  const char *s;
  constexpr bool empty()const{return !*s;}
  constexpr int size()const{int n=0;while(s[n])++n;return n;}
  constexpr const char *begin()const{return s;}
  constexpr const char *end()const{return s+size();}
  constexpr char front()const{return *s;}
  constexpr char back()const{return s[size()-1];}
  constexpr const char *c_str()const{return s;}
  constexpr bool operator!=(const char *p)const {
    int i=0;while(p[i] && p[i]==s[i])++i;return p[i]!=s[i];
  }
};
struct Device {
  Name name;
  constexpr Name getName()const{return name;}
};
struct NimBLEScan {
  Device items[4]={{ {"One"} },{ {"One"} },{ {"Two"} },{ {"?"} }};
  int runs=0,clears=0,setup=0;
  bool bad=false;
  constexpr void setActiveScan(bool on){if(on)++setup;}
  constexpr NimBLEScan getResults(int ms,bool keep){
    if(ms!=6000 || keep || clears!=runs || setup!=1)bad=true;
    if(++runs==3)items[0].name={"New"};
    return *this;
  }
  constexpr int getCount()const{return runs==1?4:runs==2?0:1;}
  constexpr const Device *getDevice(int i)const{return &items[i];}
  constexpr void clearResults(){++clears;}
};
struct Test {
  Mode mode=Picker;
  bool stopping=false,bad=false;
  int choices=1,searches=2,portMAX_DELAY=99,pdTRUE=1;
  int reads=0,posts=0,sends=0,instances=0;
  NimBLEScan scan;
  Devices results[3];
  constexpr int isalnum(char c)const{return c!='?';}
  constexpr void strcpy(char *d,const char *s){while((*d++=*s++)){}}
  constexpr NimBLEScan *getScan(){++instances;return &scan;}
  constexpr int xQueueSend(int q,uint8_t *t,int wait) {
    ++sends;
    return q==searches && *t==1 && wait==0;
  }
  constexpr int xQueueReceive(int q,uint8_t *t,int wait){
    if(q!=searches || wait!=portMAX_DELAY || posts!=reads+1)bad=true;
    *t=1;
    return ++reads<3;
  }
  constexpr void xQueueOverwrite(int q,Devices *d){
    if(q!=choices || !d->complete || d->failed || scan.clears!=posts+1)bad=true;
    results[posts++]=*d;
  }
''' + body + r'''
};
constexpr bool cycle(){
  Test t;t.pickerLoop();
  return !t.bad && !t.scan.bad && t.instances==1 && t.scan.setup==1 &&
    t.scan.runs==3 && t.scan.clears==3 && t.posts==3 && t.reads==3 &&
    t.results[0].count==2 && t.results[0].duplicate[0] &&
    t.results[1].count==0 && !t.results[1].names[0][0] &&
    t.results[2].count==1 && !t.results[2].duplicate[0] && t.results[2].names[0][0]=='N';
}
constexpr bool guarded(){
  Test t;t.mode=Vehicle;
  if(t.requestSearch())return false;
  t.mode=Demo;if(t.requestSearch())return false;
  t.mode=Picker;t.stopping=true;if(t.requestSearch())return false;
  t.stopping=false;return t.requestSearch() && t.sends==1;
}
static_assert(cycle(),"single scanner, fresh searches, copied results, clean empty list");
static_assert(guarded(),"only the active picker may enqueue a refresh");
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "picker.cpp"
    path.write_text(src)
    subprocess.run([sys.argv[1] if len(sys.argv)>1 else "g++", "-std=c++17",
                    "-Wall", "-Wextra", "-pedantic-errors", "-I", str(root),
                    "-fsyntax-only", str(path)], check=True)
print("Picker worker passed three scans and request guards")
