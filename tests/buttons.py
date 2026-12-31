"""Run synthetic CST9217 reports through the sketch's actual button handlers."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1] / "RoundGauge"
sketch = (root / "RoundGauge.ino").read_text()
# Replace board dependencies only. Compile the Demo action, hit testing,
# button handlers and gesture dispatch as constant expressions.
action = sketch[sketch.index("void action("):sketch.index("  } else if (operating==Vehicle && live::actions")]
handlers = sketch[sketch.index("void toggle("):sketch.index("void input()")]
src = r'''
#include "Options.h"
#include "Touch.h"
using namespace gauge;
constexpr int abs(int x) { return x<0 ? -x : x; }
struct Test {
  Mode operating=Demo, requested=Demo; char chosen=0;
  Screen snapshot;
  Devices devices;
  Touch touch;
  Confirmation warning;
  Units units;
  unsigned selection=0, codeIndex=0, swipes=0, taps=0, lifts=0, presses=0, gaps=0;
  DemoCodes demoCodes;
  bool dirty=false, boost=true;
  const char *notice=nullptr;
  int page=UNITS;
  struct { int pressX=-1,pressY=-1; } display;
  struct {
    Target target;
    bool boostEnabled=true;
    int searches=0;
    constexpr bool requestSearch(){ ++searches; return true; }
  } radio;
  bool confirmDevice=false;
  unsigned softTaps=0, hints=0, pickerExit=0, saveErrors=0, restarts=0;
  constexpr void changeMode(Mode m, const char* name = nullptr){ chosen=name?name[0]:0; requested=m; ++restarts; }
  constexpr void message(const char* msg){ notice=msg; }
  struct Storage {
    bool flags[4]={false,false,false,true};
    unsigned writes=0;
    bool fail=false;
    constexpr int slot(const char *key) const {
      return key[0]=='m'?0:key[0]=='f'?1:key[1]=='a'?2:3;
    }
    constexpr int putBool(const char *key,bool value){
      if(fail)return 0;
      ++writes;flags[slot(key)]=value;return 1;
    }
    constexpr bool getBool(const char *key,bool fallback) const {
      return fail?fallback:flags[slot(key)];
    }
  } prefs;
'''
src += action.replace("void action", "constexpr void action") + " } }\n"
src += (handlers.replace("void toggle","constexpr void toggle").replace("Control controlAt", "constexpr Control controlAt")
        .replace("void tap", "constexpr void tap").replace("void dispatch", "constexpr void dispatch")
        .replace("void replaceDevices", "constexpr void replaceDevices")
        .replace("face::", "display.").replace("live::", "radio."))
src += r'''
  constexpr void report(unsigned time,int x,int y,int event=6,int count=1,int tail=171) {
    int b=465-x;
    uint8_t sample[7]={uint8_t(event),uint8_t(y>>4),uint8_t(b>>4),
                       uint8_t((y&15)*16+(b&15)),0,uint8_t(count),uint8_t(tail)};
    int px=0,py=0;
    auto c=decodeReport(sample,px,py);
    dispatch(c,px,py,time);
  }
  constexpr void lift(unsigned t){ report(t,0,0,0,0); }
};
constexpr Test press(int page,int x,int y,int fault=0) {
  Test t;
  t.page=page;
  t.snapshot.diag.session=1;
  if(fault==1)t.dispatch(Contact::Gap,0,0,10);
  if(fault==2)t.dispatch(Contact::Lost,0,0,10);
  t.report(30,x,y);
  if(fault==3)t.report(50,x,y,6,1,0);
  if(fault==4)t.report(50,x,y,255,255,255);
  if(fault==5)t.report(50,x,y,6,2);
  if(fault==6)t.report(50,x+30,y);
  if(fault==7)t.report(50,x+31,y);
  if(fault==8)t.report(50,x+50,y);
  if(fault==9)t.report(50,x,y+29);
  if(fault==10)t.report(50,x,y,171);
  if(fault==11)t.report(50,x,y,6,0);
  else if(fault==12)t.dispatch(Contact::Idle,0,0,245);
  else if(fault==13)t.report(50,x,y,255,255,255);
  else if(fault!=14)t.lift(90);
  if(t.operating==Demo && t.snapshot.diag.busy)t.demoCodes.finish(t.snapshot.diag,1100);
  return t;
}
static_assert(press(UNITS,233,172).units.mph);
static_assert(press(UNITS,233,248).units.fahrenheit);
static_assert(press(UNITS,233,324).units.bar);
static_assert(press(SETTINGS,233,145).requested==Picker);
static_assert(!press(SETTINGS,233,224).boost);
static_assert(!press(SETTINGS,233,198).boost && !press(SETTINGS,233,249).boost);
static_assert(!press(SETTINGS,233,184).taps && !press(SETTINGS,233,259).taps);
static_assert(press(SETTINGS,233,303).requested==Picker);
static_assert(press(CODES,150,337).snapshot.diag.codes.items[0]==0x302);
static_assert(press(CODES,150,337).snapshot.diag.codes.items[1]==0x171);
static_assert(press(CODES,233,304).snapshot.diag.codes.count==0);
static_assert(press(UNITS,233,172,1).units.mph && press(UNITS,233,172,2).units.mph);
static_assert(press(UNITS,233,172,3).units.mph && press(UNITS,233,172,4).units.mph);
static_assert(!press(UNITS,233,172,5).taps);
static_assert(press(UNITS,233,172,6).taps && !press(UNITS,233,172,7).taps);
static_assert(press(CODES,150,337,8).swipes==1 && !press(CODES,150,337,8).taps);
static_assert(!press(SETTINGS,233,145,9).taps);
static_assert(press(UNITS,233,172,10).units.mph && press(UNITS,233,172,11).units.mph);
static_assert(!press(CODES,150,337,12).taps && !press(CODES,150,337,13).taps);
static_assert(press(UNITS,233,172,14).display.pressX==233 && !press(UNITS,233,172,14).taps);
static_assert(press(UNITS,233,172).display.pressX==-1);
constexpr bool recovery(){
  Test t=press(UNITS,233,172,13);
  t.dispatch(Contact::Idle,0,0,310);
  t.report(500,233,172); t.lift(570);
  return t.units.mph && t.taps==1;
}
static_assert(recovery());
constexpr void quiet(Test &t, unsigned base, int x, int y) {
  t.report(base,x,y);
  t.report(base+35,x,y,255,255,255);
  for(unsigned ms=45;ms<=330;ms+=10)t.dispatch(Contact::Idle,0,0,base+ms);
}
constexpr bool toggles(int page,int y,int slot,bool initial) {
  Test t;t.page=page;
  quiet(t,20,233,y);
  if(t.prefs.writes!=1 || t.prefs.flags[slot]==initial || t.restarts || t.softTaps!=1)return false;
  t.lift(370); // delayed lift cannot repeat
  quiet(t,700,233,y);
  return t.prefs.writes==2 && t.prefs.flags[slot]==initial && !t.saveErrors && t.taps==2;
}
static_assert(toggles(UNITS,172,0,false));
static_assert(toggles(UNITS,248,1,false));
static_assert(toggles(UNITS,324,2,false));
static_assert(toggles(SETTINGS,224,3,true));
constexpr bool writeFailure(){
  Test t;t.prefs.fail=true; quiet(t,20,233,172);
  return t.units.mph && t.saveErrors==1 && t.notice;
}
static_assert(writeFailure());
constexpr bool demoSwitch(Mode start) {
  Test t;t.operating=start;t.page=SETTINGS;
  t.radio.target.name[0]='A';
  quiet(t,100,233,145);
  return t.restarts==1 && t.requested==(start==Vehicle ? Demo : Picker);
}
static_assert(demoSwitch(Demo) && demoSwitch(Vehicle));
constexpr bool picker(int dir) {
  Test t;t.operating=Picker;t.devices.complete=true;t.devices.count=3;
  if(dir){
    t.report(0,200,214); t.dispatch(Contact::Gap,0,0,25); t.report(50,200+dir*80,214);
  } else quiet(t,0,233,350);
  if(dir){t.lift(90);return t.restarts==0 && !t.selection && !t.confirmDevice && !t.taps;}
  return t.restarts==1 && t.requested==Demo && t.selection==0 && t.pickerExit==2;
}
static_assert(picker(0) && picker(1) && picker(-1));
constexpr bool selectOnce(){
  Test t;t.operating=Picker;t.devices.complete=true;t.devices.count=2;
  t.report(0,316,214); t.lift(70);
  if(!t.confirmDevice || t.restarts)return false;
  quiet(t,300,330,271);
  if(t.restarts)return false;
  t.report(900,330,271);t.lift(960);
  return t.requested==Vehicle && t.restarts==1;
}
static_assert(selectOnce());
constexpr bool held(int y,int page){
  Test t;t.page=page;
  for(unsigned ms=10;ms<=2100;ms+=35)t.report(ms,233,y);
  t.lift(2150);
  return !t.taps && !t.restarts && !t.prefs.writes;
}
static_assert(held(224,SETTINGS) && held(145,SETTINGS) && held(172,UNITS));
constexpr bool pickerSwipes(){
  for(int state=0;state<4;++state)for(int side=-1;side<=1;side+=2)
    for(int row=0;row<5;++row){
      Test t;t.operating=Picker;t.devices.complete=state>0;t.devices.count=state>=2?3:0;
      t.confirmDevice=state==3;
      int ys[]={100,210,273,350,210};
      int x=row==4?316:150;
      t.report(0,x,ys[row]);
      t.report(18,x+side*22,ys[row]);
      t.report(42,x+side*74,ys[row]);
      t.dispatch(Contact::Idle,0,0,80);
      t.dispatch(Contact::Idle,0,0,200);
      t.lift(280);
      if(t.taps||t.restarts||t.selection||t.swipes||t.confirmDevice!=(state==3))return false;
    }
  return true;
}
static_assert(pickerSwipes());
constexpr bool demoExit(){
  for(int state=0;state<4;++state) {
    Test t;t.operating=Picker;t.devices.complete=state>0;t.devices.count=state>=2?3:0;
    t.confirmDevice=state==3;
    quiet(t,20,233,350);
    if(t.taps!=1||t.restarts!=1||t.requested!=Demo||t.pickerExit!=2)return false;
  }
  return true;
}
static_assert(demoExit());
constexpr bool pickerRefresh(bool soft){
  Test t;t.operating=Picker;t.devices.complete=true;t.devices.count=3;t.selection=2;
  if(soft)quiet(t,0,233,273);
  else {t.report(0,233,273);t.lift(90);}
  if(t.devices.complete||t.devices.count||t.selection||t.confirmDevice||!t.dirty)return false;
  quiet(t,600,233,273);
  t.report(1100,316,210);t.lift(1200);
  if(t.confirmDevice||t.restarts||t.prefs.writes||t.taps!=1||t.radio.searches!=1)return false;
  Devices empty;
  empty.complete=true;
  t.replaceDevices(empty);
  t.report(1500,233,273);t.lift(1580);
  if(t.devices.complete||t.radio.searches!=2||t.restarts||t.prefs.writes)return false;
  Devices newer;
  newer.count=1;newer.complete=true;
  t.report(2000,316,210); // contact starts before this result arrives
  t.replaceDevices(newer);t.lift(2080);
  if(t.confirmDevice||t.restarts||t.selection)return false;
  t.report(2500,316,210);t.lift(2580);
  if(!t.confirmDevice||t.restarts)return false;
  t.replaceDevices(empty);
  return !t.selection&&!t.confirmDevice&&!t.restarts&&!t.prefs.writes&&t.radio.searches==2;
}
static_assert(pickerRefresh(false) && pickerRefresh(true));
constexpr bool exitDuringRefresh(){
  Test t;t.operating=Picker;t.devices.complete=true;
  quiet(t,10,233,273);
  quiet(t,600,233,350);
  return t.radio.searches==1&&t.restarts==1&&t.requested==Demo;
}
static_assert(exitDuringRefresh());

constexpr bool dtcFlow(int fault){
  Test t;t.page=CODES;t.snapshot.diag.session=1;
  quiet(t,10,150,337);
  auto &d=t.snapshot.diag;
  if(!d.busy || d.codes.valid || d.emptyResult())return false;
  if(t.demoCodes.finish(d,t.demoCodes.start+959))return false;
  if(!t.demoCodes.finish(d,t.demoCodes.start+960))return false;
  if(d.codes.count!=2 || d.codes.items[0]!=0x302 || d.busy)return false;
  quiet(t,1300,233,207);
  if(t.codeIndex!=1)return false;
  quiet(t,1800,316,337);
  if(!t.warning.open || t.demoCodes.cleared)return false;
  if(fault==6) {
    t.report(2300,233,366);t.lift(2380);
    return !t.warning.open && !t.demoCodes.cleared && d.codes.count==2;
  }
  for(unsigned ms=2300;ms<=5400;ms+=50){
    if(fault==1 && ms==3200)t.report(ms,233,250,255,255,255);
    else if(fault==2 && ms==3200)t.report(ms,233,250,6,1,0);
    else if(fault==3 && ms==3200)t.lift(ms);
    else if(fault==4 && ms==3200)t.report(ms,233,310);
    else if(fault==5 && ms>=3200 && ms<3500)t.dispatch(Contact::Idle,0,0,ms);
    else if(fault==7 && ms==3200)t.report(ms,233,250,6,2);
    else t.report(ms,ms<3200?190:265,ms<3200?230:282);
    if(ms<5300 && t.demoCodes.cleared)return false;
  }
  t.lift(5500);
  if(fault) {
    if(!t.warning.open||!t.warning.retry||t.demoCodes.cleared||d.busy)return false;
    for(unsigned ms=6000;ms<=9000;ms+=50) {
      t.report(ms,233,255);
      if(ms<9000 && t.demoCodes.cleared)return false;
    }
    t.lift(9100);
  }
  if(!t.demoCodes.cleared || !d.busy || t.warning.open || d.emptyResult())return false;
  if(!t.demoCodes.finish(d,10100)||!d.emptyResult())return false;
  quiet(t,10500,233,337);
  if(!d.busy || d.emptyResult() || !t.demoCodes.finish(d,11800) || !d.emptyResult())return false;
  quiet(t,12300,233,271);
  if(!d.busy||t.demoCodes.cleared||!t.demoCodes.finish(d,13600))return false;
  return !t.restarts && d.codes.count==2 && d.codes.items[1]==0x171 && d.revision==4;
}
static_assert(dtcFlow(0),"drift inside, rescan, reset");
static_assert(dtcFlow(1),"end hint requires new hold");
static_assert(dtcFlow(2),"report gap");
static_assert(dtcFlow(3),"early lift");
static_assert(dtcFlow(4),"left target");
static_assert(dtcFlow(5),"stale contact");
static_assert(dtcFlow(6),"cancel");
static_assert(dtcFlow(7),"second finger");
constexpr bool cancelAt(int x,int y,bool inside,int scenario=0) {
  Test t;t.page=CODES;
  auto &d=t.snapshot.diag;
  d.session=1;d.codes.valid=true;d.codes.count=2;
  t.warning.arm(d,0);
  if(scenario){
    for(unsigned ms=500;ms<3500;ms+=100)t.report(ms,233,257);
    if(!t.warning.holding || !t.warning.open || t.demoCodes.cleared)return false;
    if(scenario==3)t.dispatch(Contact::Lost,0,0,3430);
  }
  unsigned now=scenario==2?3750:3500;
  t.report(now,x,y);
  if(t.warning.open==inside || t.warning.holding || t.demoCodes.cleared)return false;
  // The tail must never select the exposed Scan Codes or Clear controls.
  t.report(now+25,150,337);t.report(now+60,316,337);t.lift(now+90);
  return !t.warning.open && !t.taps && !t.swipes && !t.restarts &&
         !t.demoCodes.cleared && !d.busy && d.codes.count==2;
}
static_assert(cancelAt(233,375,true) && cancelAt(233,366,true),"center and previous center");
static_assert(cancelAt(102,338,true) && cancelAt(363,411,true),"visible corners");
static_assert(cancelAt(73,340,true) && cancelAt(393,340,true),"side margins");
static_assert(cancelAt(233,330,true) && cancelAt(233,431,true),"top and bottom margins");
static_assert(cancelAt(72,340,false) && cancelAt(394,340,false),"horizontal near misses");
static_assert(cancelAt(233,329,false) && cancelAt(233,432,false),"vertical near misses");
static_assert(cancelAt(233,306,false) && cancelAt(233,321,false),"guard space and retry");
static_assert(cancelAt(233,330,true,1),"cancel at three seconds wins over confirmation");
static_assert(cancelAt(233,420,true,2) && cancelAt(233,375,true,3),"stale or interrupted hold");
constexpr bool resetIsolation() {
  Test t;t.operating=Vehicle;t.page=CODES;t.snapshot.diag.session=2;
  t.demoCodes.cleared=true;
  t.report(0,233,271);t.lift(70);
  if(t.taps || !t.demoCodes.cleared)return false;
  t.tap(Control::DemoReset,100);
  return !t.snapshot.diag.busy && t.demoCodes.cleared && !t.snapshot.diag.emptyResult();
}
static_assert(resetIsolation());
constexpr bool wraps(){
  Diagnostics d;
  DemoCodes demo;
  demo.begin(d,0xffffff00);
  return !demo.finish(d,500) && demo.finish(d,704) && d.codes.valid;
}
static_assert(wraps());
constexpr bool noFallback(){
  Test t;t.operating=Vehicle;t.page=CODES;t.snapshot.diag.session=1;
  t.snapshot.diag.codes.valid=true;t.snapshot.diag.codes.count=1;
  quiet(t,0,150,337); quiet(t,600,316,337);
  return !t.taps && !t.warning.open;
}
static_assert(noFallback());
constexpr bool noAutomaticUse(){
  Test t;t.operating=Picker;t.devices.complete=true;t.devices.count=2;
  quiet(t,0,316,214);
  if(t.restarts || t.confirmDevice)return false;
  t.report(600,233,350); t.lift(670);
  return t.pickerExit==1 && t.requested==Demo && t.restarts==1;
}
static_assert(noAutomaticUse());
constexpr Test onList(){
  Test t;t.operating=Picker;t.devices.complete=true;t.devices.count=3;
  t.devices.names[0][0]='A';t.devices.names[1][0]='B';t.devices.names[2][0]='C';
  t.selection=1;
  return t;
}
constexpr bool backFlow(bool soft) {
  auto t=onList();
  t.report(0,316,210);t.lift(65);
  if(!t.confirmDevice||t.restarts||t.chosen)return false;
  if(soft)quiet(t,500,136,271);
  else {t.report(500,136,271);t.lift(570);}
  if(t.confirmDevice||t.selection!=1||t.devices.names[1][0]!='B'||t.devices.count!=3||
     !t.devices.complete||t.radio.searches||t.prefs.writes||t.restarts||t.chosen)return false;
  if(!soft){
    t.report(655,136,271);t.lift(710);
    if(t.radio.searches||t.restarts||t.taps!=2)return false;
  }
  t.report(1200,150,210);t.lift(1260);
  if(t.selection!=2||t.restarts||t.confirmDevice)return false;
  t.report(1600,316,210);t.lift(1650);
  if(!t.confirmDevice||t.restarts)return false;
  t.report(2000,330,271);t.lift(2070);
  return t.restarts==1&&t.requested==Vehicle&&t.chosen=='C'&&!t.radio.searches;
}
static_assert(backFlow(false)&&backFlow(true),"Back preserves results, position and supports a later separate Connect");
constexpr bool targetAt(int x,int y,Control expected){
  auto t=onList();t.confirmDevice=true;
  return t.controlAt(x,y,0)==expected;
}
static_assert(targetAt(54,241,Control::Back)&&targetAt(217,300,Control::Back));
static_assert(targetAt(248,241,Control::Connect)&&targetAt(411,300,Control::Connect));
static_assert(targetAt(53,271,Control::None)&&targetAt(412,271,Control::None));
static_assert(targetAt(218,271,Control::None)&&targetAt(233,271,Control::None)&&targetAt(247,271,Control::None));
static_assert(targetAt(330,240,Control::None)&&targetAt(330,301,Control::None)&&targetAt(233,311,Control::DemoOn));
constexpr bool stale(int origin) {
  auto t=onList();t.confirmDevice=origin!=0;
  t.report(0,origin==0?316:origin==1?330:136,origin==0?210:271);
  Devices other;other.complete=true;other.count=2;other.names[0][0]='Z';
  t.replaceDevices(other);t.lift(70);
  t.tap(Control::Connect,100);
  return !t.restarts&&!t.taps&&!t.confirmDevice&&!t.chosen&&!t.radio.searches&&!t.selection;
}
static_assert(stale(0)&&stale(1)&&stale(2),"stale selection discarded on list replacement");
constexpr bool rejected(){
  auto t=onList();t.devices.duplicate[1]=true;
  t.tap(Control::Use,0);if(t.confirmDevice)return false;
  t.confirmDevice=true;
  t.tap(Control::Connect,5);
  t.selection=4;t.tap(Control::Connect,10);
  t.selection=2;t.devices.complete=false;t.tap(Control::Connect,20);
  return !t.restarts&&!t.chosen;
}
static_assert(rejected(),"duplicate, invalid and stale entries cannot connect");
constexpr bool crosses(bool left) {
  auto t=onList();t.confirmDevice=true;
  t.report(0,left?330:136,271);t.report(35,233,271);t.report(70,left?136:330,271);
  t.lift(100);
  return t.confirmDevice&&!t.taps&&!t.swipes&&!t.restarts&&!t.radio.searches;
}
static_assert(crosses(true)&&crosses(false),"cross-button swipes ignored");
constexpr bool retrySearch(){
  auto t=onList();t.confirmDevice=true;
  t.report(0,136,271);t.lift(50);
  t.report(401,136,271);t.lift(455);
  return !t.confirmDevice&&!t.restarts&&!t.devices.complete&&t.radio.searches==1;
}
static_assert(retrySearch(),"intentional refresh still works after bounce window");

// Windows-only D1 coverage. Exercise both picker controls with the same
// reports, including the exact edge of the release window.
constexpr bool pickerBoundary(bool connecting, Contact middle, unsigned up, bool expect) {
  Test t; t.operating=Picker;t.devices.complete=true;t.devices.count=1;
  t.confirmDevice=connecting;
  const int x=connecting?330:316, y=connecting?271:210;
  t.report(500,x,y);
  t.dispatch(middle,0,0,615);
  if(t.restarts || t.confirmDevice!=connecting || t.taps)return false;
  t.lift(500+up);
  return t.confirmDevice==(connecting||expect) && t.taps==unsigned(expect)
      && t.restarts==unsigned(connecting&&expect) && !t.softTaps &&
      (!t.restarts || t.requested==Vehicle);
}
constexpr bool pickerWindows(bool connecting){
  return pickerBoundary(connecting,Contact::EndHint,150,true) &&
         pickerBoundary(connecting,Contact::EndHint,200,true) &&
         pickerBoundary(connecting,Contact::EndHint,201,false) &&
         pickerBoundary(connecting,Contact::Lost,150,false) &&
         pickerBoundary(connecting,Contact::Gap,150,false);
}
static_assert(pickerWindows(false),"Use requires a real release in time");
static_assert(pickerWindows(true),"Connect requires a real release in time");
constexpr bool noDiagnosticHint(){
  Test t;t.operating=Vehicle;t.page=CODES;
  t.snapshot.diag.session=1;t.snapshot.diag.codes.valid=true;t.snapshot.diag.codes.count=1;
  t.report(100,316,337);
  t.dispatch(Contact::EndHint,0,0,225);
  t.lift(250);
  return !t.warning.open && !t.taps && !t.restarts;
}
static_assert(noDiagnosticHint(),"Picker release tolerance cannot arm a live clear");
constexpr bool swipeBoundary(int distance,int vertical,int expected){
  Test t;t.page=SETTINGS;
  t.report(500,233,224);
  t.dispatch(Contact::EndHint,0,0,513);
  t.report(538,233+distance,224+vertical);
  t.report(560,233+distance,224+vertical);
  t.lift(575);
  return !t.taps && t.boost && !t.restarts && !t.prefs.writes &&
         t.page==expected && t.swipes==unsigned(expected!=SETTINGS);
}
static_assert(swipeBoundary(40,0,CODES)&&swipeBoundary(-40,0,UNITS),"40 px either direction");
static_assert(swipeBoundary(39,0,SETTINGS)&&swipeBoundary(-32,0,SETTINGS),"dead zone");
static_assert(swipeBoundary(42,32,SETTINGS)&&swipeBoundary(-42,20,UNITS),"direction guard");

'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "buttons.cpp"
    path.write_text(src)
    subprocess.run([sys.argv[1] if len(sys.argv)>1 else "g++", "-std=c++17",
                    "-Wall", "-Wextra", "-pedantic-errors", "-I", str(root),
                    "-fsyntax-only", str(path)], check=True)
print(src.count("static_assert("), "button replay checks passed")
