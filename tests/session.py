"""Static simulation of the candidate's actual BLE loop. No OS radio or serial access."""
from pathlib import Path
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]/"RoundGauge"
live=(root/"Live.h").read_text()
ask=live[live.index("bool ask("):live.index("bool requestSearch()")]
connect=live[live.index("const char *session()"):live.index("// Only this worker")]
cleanup=live[live.index("    const char *reason = session();"):live.index("    delay(3000);")+len("    delay(3000);")]
# Execute the same decision branches at compile time. Replace just external
# hardware interfaces and initialize local arrays for C++17 constant evaluation.
ask=ask.replace("bool ask(", "constexpr bool ask(").replace("char line[12];","char line[12]={};").replace("char c;","char c=0;")
connect=connect.replace("const char *session()", "constexpr const char *session()")
source=r'''
#include "Options.h"
using namespace gauge;
constexpr bool same(const char *a,const char *b){
 while(*a && *a==*b){++a;++b;}
 return *a==*b;
}
struct Name {
 constexpr bool operator!=(const char *s)const{return !same(s,"Demo");}
};
struct NimBLEAdvertisedDevice {constexpr Name getName()const{return Name{};}};
struct FakeScan {
 NimBLEAdvertisedDevice adv;
 int count=1, searches=0, clears=0;
 constexpr void setActiveScan(bool){}
 constexpr int getCount()const{return count;}
 constexpr FakeScan getResults(unsigned ms){if(ms==5000)++searches;return *this;}
 constexpr const NimBLEAdvertisedDevice *getDevice(int i)const{return i<2?&adv:nullptr;}
 constexpr void clearResults(){++clears;}
};
struct Logger {
 int incomplete=0, ok=0;
 constexpr void println(const char *msg){if(same(msg,"Adapter OK"))++ok;}
 constexpr void printf(const char *msg,const char *cmd){
   if(same(msg,"Incomplete reply to %s\n") && same(cmd,"0105"))++incomplete;
 }
};
struct Fixture {
 using NimBLERemoteCharacteristic=Fixture;
 using NimBLEUUID=const char*;
 Fixture *client=this;
 Target target;
 FakeScan radio;
 Logger Serial;
 Screen state, beforeReset;
 int linkError=0, pdTRUE=1, actions=2, bytes=1, receive=0;
 int attempts=0, packets=0, tries[8]={}, bad=0, nclear=0, pending=0, drops=0;
 int lo=0,hi=0,lat=0,supervision=0,timeout=0;
 bool success=false, connected=false, compatibility=false, stopping=false;
 bool uncertain=false, overrun=false, boostEnabled=false, service=true;
 Mode mode=Vehicle;
 uint32_t clock=1,epoch=0;
 const char *coolant="41055A>",*incoming="";
 bool queueOnTimeout=false;
 constexpr Fixture(){target.name[0]='D';target.name[1]='e';target.name[2]='m';target.name[3]='o';}
 constexpr FakeScan *getScan(){return &radio;}
 constexpr void setConnectionParams(int a,int b,int c,int d){lo=a;hi=b;lat=c;supervision=d;}
 constexpr void setConnectTimeout(int t){timeout=t;}
 constexpr bool connect(const NimBLEAdvertisedDevice *p,bool clean,bool asyncConnect,bool mtu){
   if(!p||!clean||asyncConnect||lat)++bad;
   int profile=lo==24 && hi==40 && supervision==256 && timeout==6000 && mtu ? 1 :
               lo==12 && hi==24 && supervision==400 && timeout==12000 && !mtu ? 2 : 0;
   if(!profile)++bad;
   tries[attempts++]=profile;
   connected=success;
   return connected;
 }
 constexpr int getLastError()const{return 17;}
 constexpr Fixture *getService(NimBLEUUID){return service?this:nullptr;}
 constexpr Fixture *getCharacteristic(NimBLEUUID){return this;}
 constexpr bool canWrite()const{return true;}
 constexpr bool canWriteNoResponse()const{return false;}
 constexpr bool canNotify()const{return true;}
 constexpr bool subscribe(bool,int){return true;}
 constexpr bool isConnected()const{return connected;}
 constexpr void disconnect(){connected=false;++drops;}
 constexpr uint32_t millis()const{return clock;}
 constexpr void delay(int ms){clock+=ms;}
 constexpr int pdMS_TO_TICKS(int n)const{return n;}
 constexpr int snprintf(char* out,int,const char *,const char *cmd){
   int i=0;while(cmd[i]){out[i]=cmd[i];++i;}out[i++]='\r';out[i]=0;return i;
 }
 constexpr bool writeValue(char *cmd,int,bool){
   ++packets;
   if(same(cmd,"010C\r"))incoming="410C0BB8>";
   else if(same(cmd,"010D\r"))incoming="410D64>";
   else if(same(cmd,"0105\r")){incoming=coolant;if(queueOnTimeout)pending=1;}
   else if(same(cmd,"010F\r"))incoming="410F3C>";
   else if(cmd[0]=='A'&&cmd[1]=='T')incoming="OK>";
   else {if(same(cmd,"04\r"))++nclear;++bad;return false;}
   return true;
 }
 constexpr int xQueueReceive(int,char *c,int wait){
   if(!*incoming){clock+=wait;return 0;}
   *c=*incoming++;return 1;
 }
 constexpr int xQueueReceive(int,Ticket *,int){return pending;}
 constexpr void xQueueReset(int queue){if(queue==actions)pending=0;else incoming="";}
 constexpr bool perform(Fixture *,Ticket){++bad;return false;}
 constexpr bool readPressure(Fixture *,bool){++bad;return false;}
 constexpr void publish(const char *label){
   state.status=label;
   // Stop after the first complete poll round. The production loop is continuous.
   if(state.samples[INTAKE].when)stopping=true;
 }
'''
source+=ask+connect.replace("NimBLEDevice::getScan()", "getScan()")
source+='\n constexpr const char *cycle(){\n'+cleanup.replace("NimBLEDevice::getScan()", "getScan()").replace("state = Screen{};","beforeReset=state;state = Screen{};")+r'''
   return reason;
 }
};
constexpr bool retries(){
 Fixture f;
 for(int n=0;n<3;n++) {
   if(!same(f.cycle(),"NO LINK") || f.tries[n]!=1+n%2 || f.linkError!=17 || f.packets)return false;
 }
 f.success=true;
 if(!same(f.cycle(),"STOP") || f.tries[3]!=2 || f.linkError || f.bad || !f.compatibility)return false;
 if(f.Serial.ok!=1 || f.epoch!=1 || f.beforeReset.samples[SPEED].value!=100)return false;
 f.stopping=false;f.success=false;
 if(!same(f.cycle(),"NO LINK") || f.tries[4]!=2 || f.compatibility)return false;
 return !f.bad && !f.nclear && f.radio.searches==5 && f.radio.clears==5;
}
constexpr bool discovery(){
 Fixture f;
 f.radio.count=0;
 if(!same(f.cycle(),"NOT FOUND"))return false;
 f.radio.count=2;
 if(!same(f.cycle(),"DUPLICATE"))return false;
 f.radio.count=1;f.target.name[0]='d';
 if(!same(f.cycle(),"NOT FOUND"))return false;
 f.target.name[0]='D';f.stopping=true;
 return same(f.cycle(),"STOP") && !f.attempts && !f.packets && !f.compatibility;
}
constexpr bool serviceFailure(){
 Fixture f; f.success=true;f.service=false;
 return same(f.cycle(),"SERVICE") && !f.compatibility && !f.linkError && !f.packets && f.drops==1;
}
constexpr bool timedOut(const char *partial){
 Fixture f;f.success=true;f.coolant=partial;f.queueOnTimeout=true;
 if(!same(f.cycle(),"RETRY") || f.Serial.incomplete!=1 || f.clock<9001 || f.packets!=8)return false;
 if(f.beforeReset.samples[COOLANT].value!=missing || f.beforeReset.samples[INTAKE].when)return false;
 if(f.state.samples[RPM].value!=missing || f.state.diag.session || f.pending || f.drops!=1)return false;
 if(f.radio.clears!=1 || f.epoch!=1 || f.compatibility || f.connected)return false;
 f.coolant="410582>";f.queueOnTimeout=false;
 if(!same(f.cycle(),"STOP") || f.epoch!=2 || f.Serial.ok!=2 || f.attempts!=2)return false;
 return f.tries[0]==1 && f.tries[1]==1 && f.beforeReset.samples[COOLANT].value==90 &&
        f.beforeReset.samples[RPM].value==750 && !f.bad && !f.nclear;
}
constexpr bool completedInvalid(const char *payload){
 Fixture f;f.success=true;f.coolant=payload;
 return same(f.cycle(),"STOP") && !f.Serial.incomplete && f.beforeReset.samples[COOLANT].value==missing &&
        f.beforeReset.samples[INTAKE].value==20 && !f.bad && !f.nclear;
}
static_assert(retries(),"profile alternation, error reset and retention");
static_assert(discovery(),"absent, duplicate, different case and stop");
static_assert(serviceFailure(),"GATT failure is not a failed link");
static_assert(timedOut("4105"),"partial 0105, pending action discarded, recovery");
static_assert(timedOut("410582"),"complete payload but no prompt");
static_assert(timedOut(""),"silent adapter");
static_assert(completedInvalid("NO DATA>"),"negative data remains missing");
static_assert(completedInvalid("4105>"),"short completed frame is not a timeout");
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/"session.cpp"
    path.write_text(source)
    subprocess.run([sys.argv[1] if len(sys.argv)>1 else 'g++','-std=c++17',
                    '-Wall','-Wextra','-pedantic-errors','-I',str(root),
                    '-fsyntax-only',str(path)],check=True)
print("8 session assertions passed including profile retries and 0105 timeout/recovery")
