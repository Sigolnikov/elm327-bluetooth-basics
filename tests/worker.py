"""Compile the diagnostic worker against a fake transport. No BLE or hardware."""
from pathlib import Path
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
src=(root/"RoundGauge/Live.h").read_text()
body=src[src.index("bool readCodes"):src.index("const char *session()")]
body=body.replace("bool readCodes(","constexpr bool readCodes(").replace("bool perform(","constexpr bool perform(").replace("bool readPressure(","constexpr bool readPressure(")
s=r'''
#include "Options.h"
using namespace gauge;
constexpr bool eq(const char *a,const char*b) {
 while(*a && *a==*b){a++;b++;}
 return *a==*b;
}
struct NimBLERemoteCharacteristic {};
struct Fake {
 Screen state;
 Mode mode=Vehicle;
 bool stopping=false,uncertain=false,boostEnabled=true;
 bool connected=true;
 int bytes=0,calls=0,writes=0,scans=0;
 uint32_t clock=500;
 const char *speed="410D00>",*rpm="410C0000>",*ack="44>",*codes="4300>";
 Fake *client=this;
 constexpr bool isConnected() const{return connected;}
 constexpr int uxQueueMessagesWaiting(int n){return n;}
 constexpr uint32_t millis(){return clock;}
 constexpr void delay(int n){clock+=n;}
 constexpr void publish(const char*){}
 constexpr bool ask(NimBLERemoteCharacteristic*,const char *cmd,Reply &r,uint32_t) {
    ++calls;
    const char *s=nullptr;
    if(eq(cmd,"010D")) s=speed;
    if(eq(cmd,"010C")) s=rpm;
    if(eq(cmd,"04")){++writes;s=ack;}
    if(eq(cmd,"ATDPN"))s="A6>";
    if(eq(cmd,"03")){++scans;s=codes;}
    if(!s)return false;
    while (*s) r.push(*s++);
    return r.done;
 }
'''
s+=body+r'''
};
constexpr bool run(int test) {
 Fake m{};
 auto &d=m.state.diag;
 d.session=2; d.revision=7; d.scanned=450;
 d.codes.valid=true;d.codes.count=1;d.codes.items[0]=0x0302;
 Ticket t{Clear,2,7,500};
 if(test==1)t.action=Scan;
 if(test==2)m.speed="410D01>";
 if(test==3)m.rpm="NO DATA>";
 if(test==4)m.stopping=true;
 if(test==5)d.session=3;
 if(test==6)m.ack="7F0422>";
 if(test==7)m.ack="";
 if(test==8)m.codes="43010302>";
 if(test==9)m.codes="NO DATA>";
 if(test==10)m.bytes=1;
 if(test==11)m.mode=Demo;
 if(test==12)m.connected=false;
 if(test==13)m.clock=3000;
 if(test==14)m.rpm="410C0001>";
 bool ok=m.perform(nullptr,t);
 if(test==0 && (!ok || !d.codes.valid || d.codes.count || m.scans!=1 || m.writes!=1 || m.calls!=5))return false;
 if(test==1 && (!ok || m.scans!=1 || m.calls!=2))return false;
 if(test==6 || test==7) {
   if(!m.uncertain || m.writes!=1 || m.scans || ok!=(test==6))return false;
 } else if(test==8 || test==9) {
   if(m.scans!=1 || m.writes!=1 || d.codes.valid!=(test==8) || d.codes.count!=(test==8))return false;
 } else if(test!=0 && m.writes)return false;
 int sent=m.writes;
 m.perform(nullptr,t);
 return m.writes==sent;
}
constexpr bool suite(){for(int i=0;i<15;i++)if(!run(i))return false;return true;}
static_assert(suite(),"offline worker script");
'''
with tempfile.TemporaryDirectory() as tmp:
    source=Path(tmp)/"worker.cpp"
    source.write_text(s)
    compiler=sys.argv[1] if len(sys.argv)>1 else "g++"
    subprocess.run([compiler,"-std=c++14","-Wall","-Wextra","-pedantic-errors",
                    "-I",str(root/"RoundGauge"),"-fsyntax-only",str(source)],check=True)
print("15 offline diagnostic scenarios passed")
