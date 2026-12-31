#include <Preferences.h>
#include "Live.h"
#include "Panel.h"
#include "Face.h"

using namespace gauge;

Screen snapshot;
Preferences prefs;
Mode operating = Demo;
Units units;
bool boost = true, dirty = true;
int page = RPM;
Devices devices;
unsigned selection = 0, codeIndex = 0;
Confirmation warning;
Touch touch;
uint32_t swipes=0, gaps=0, taps=0, lifts=0, presses=0;
const char *notice = nullptr;
uint32_t noticeTime = 0;
DemoCodes demoCodes;
bool confirmDevice=false;
uint32_t hints=0, softTaps=0, saveErrors=0;
uint8_t pickerExit=0; // 1 button, 2 debounced button

void message(const char *text) {
  notice = text;
  noticeTime = millis();
  dirty = true;
  Serial.println(text);
}

void changeMode(Mode next, const char *name = nullptr) {
  live::stopping = true;
  warning = {};
  if (live::actions) xQueueReset(live::actions);
  if (operating==Picker && next==Demo) prefs.putUChar("exit024",pickerExit);
  if (next==Picker) prefs.putUChar("exit024",0);
  bool ok = !name || prefs.putString("target",name)==strlen(name);
  if (ok) ok = prefs.putUChar("mode",next)==1;
  if (!ok) {
    prefs.putUChar("mode",Demo);
    Serial.println("Storage error");
  } else Serial.println("Saved. Restarting.");
  face::transition(panel::pixels,!ok || next==Demo);
  panel::show();
  delay(1150);
  ESP.restart();
}

void console() {
  static char line[192];
  static unsigned used = 0;
  static bool invalid = false;
  for (int count = 0; count < 64 && Serial.available(); ++count) {
    int c = Serial.read();
    if (c == '\r' || c == '\n') {
      line[used] = 0;
      Target check;
      if (!invalid && used) {
        if (!strcmp(line,"STATUS")) {
          Serial.printf("D2 linkError=%d\n",live::linkError.load());
          Serial.printf("RoundGauge 02.4 %s rev=D page=%d swipes=%lu gaps=%lu presses=%lu lifts=%lu taps=%lu hints=%lu soft=%lu exit=%u saveErrors=%lu busy=%u codes=%u hold=%u boost=%d mph=%d F=%d bar=%d\n",
                        operating==Demo ? "DEMO" : operating==Picker ? "PICKER" : "VEHICLE",
                        page, (unsigned long)swipes, (unsigned long)gaps,
                        (unsigned long)presses,(unsigned long)lifts,(unsigned long)taps,
                        (unsigned long)hints,(unsigned long)softTaps,unsigned(pickerExit),(unsigned long)saveErrors,
                        unsigned(snapshot.diag.busy),snapshot.diag.codes.count,unsigned(warning.holding),boost,
                        units.mph,units.fahrenheit,units.bar);
        } else if (!strcmp(line,"DEMO")) changeMode(Demo);
        else if (!strncmp(line,"LIVE ",5) && check.parse(line+5)) changeMode(Vehicle,line+5);
        else Serial.println("Use DEMO or LIVE name or LIVE name|service|write|notify");
      } else if (invalid) Serial.println("Invalid command");
      used = 0;
      invalid = false;
    } else if (c < 32 || used == sizeof(line)-1) invalid = true;
    else line[used++] = char(c);
  }
}

void setup() {
  Serial.begin(115200);
  bool saved = false;
  if (prefs.begin("round-gauge",false)) {
    pickerExit=prefs.getUChar("exit024",0);
    saved = live::target.parse(prefs.getString("target","").c_str());
    uint8_t mode = prefs.getUChar("mode",saved ? Vehicle : Demo);
    // First boot after this update always starts offline. Keep the saved
    // adapter and units. Subsequent explicit mode changes persist as usual.
    if (!prefs.getBool("touch024b",false)) {
      mode = Demo;
      if (prefs.putUChar("mode",Demo)==1) prefs.putBool("touch024b",true);
    }
    operating = mode==Picker ? Picker : chooseMode(mode!=Vehicle,saved);
    units = {prefs.getBool("mph"),prefs.getBool("fahrenheit"),prefs.getBool("bar")};
    boost = prefs.getBool("boost",true);
  }
  if (!panel::begin()) {
    for (;;) {
      Serial.println("Display init failed. Check board and OPI PSRAM.");
      delay(1500);
    }
  }
  if (operating==Demo) {
    snapshot.status="DEMO";
    snapshot.diag.session=1;
  } else if (!live::start(operating,boost)) {
    snapshot.status="BLE FAIL";
    devices.failed=true;
  }
}

void action(Action kind, uint32_t now) {
  auto &d=snapshot.diag;
  Ticket t{kind,d.session,d.revision,now};
  if (!d.accepts(t,now)) return;
  codeIndex=0;
  notice=nullptr;
  if (operating==Demo) {
    if (kind==Clear) demoCodes.cleared=true;
    demoCodes.begin(d,now);
  } else if (operating==Vehicle && live::actions && xQueueSend(live::actions,&t,0)==pdTRUE) {
    message("REQUESTED");
  } else message("BUSY");
}

void toggle(const char *key, bool &option) {
  option=!option;
  if (prefs.putBool(key,option)!=1 || prefs.getBool(key,!option)!=option) {
    ++saveErrors;
    message("SAVE FAILED");
  }
}

Control pressed=Control::None;
bool returnedToList=false;
uint32_t returnedAt=0;

void replaceDevices(const Devices &next) {
  // A press that started on an older list must never select a new entry.
  if (pressed!=Control::None && pressed!=Control::DemoOn) {
    pressed=Control::None;
    touch.suppressed=true;
    face::pressX=face::pressY=-1;
  }
  returnedToList=false;
  devices=next;
  selection=0;
  confirmDevice=false;
  dirty=true;
}

Control controlAt(int x,int y,uint32_t now) {
  if (operating==Picker) {
    if (abs(y-350)<=39 && abs(x-233)<=145) return Control::DemoOn;
    if (!devices.complete || devices.failed) return Control::None;
    if (confirmDevice) {
      if (insideChoice(x,y,backX)) return Control::Back;
      if (selection<devices.count && selection<16 && !devices.duplicate[selection] &&
          insideChoice(x,y,connectX)) return Control::Connect;
      return Control::None;
    }
    // A second quick tap on Back must not hit the underlying search button.
    if (returnedToList && now-returnedAt<350 && abs(y-273)<=26) return Control::None;
    if (returnedToList && now-returnedAt>=350) returnedToList=false;
    if (abs(y-273)<=26 && abs(x-233)<=143) return Control::Rescan;
    if (selection<devices.count && selection<16 && abs(y-210)<=26) {
      if (abs(x-150)<=74) return Control::NextDevice;
      if (abs(x-316)<=74 && !devices.duplicate[selection]) return Control::Use;
    }
  } else if (page==SETTINGS && abs(x-233)<=158) {
    if (abs(y-145)<=26) return Control::ModeToggle;
    if (abs(y-224)<=26) return Control::BoostToggle;
    if (abs(y-303)<=26) return Control::Adapter;
  } else if (page==UNITS && abs(x-233)<=158) {
    if (abs(y-172)<=26) return Control::SpeedUnit;
    if (abs(y-248)<=26) return Control::TempUnit;
    if (abs(y-324)<=26) return Control::PressureUnit;
  } else if (page==CODES) {
    const auto &d=snapshot.diag;
    if (d.busy) return Control::None;
    if (abs(y-207)<=26 && abs(x-233)<=122 && d.codes.valid && d.codes.count>1) return Control::NextCode;
    if (operating==Demo && abs(y-271)<=26 && abs(x-233)<=137) return Control::DemoReset;
    if (abs(y-337)<=26 && d.session && (d.eligible(now) ? abs(x-150)<=79 : abs(x-233)<=138))
      return Control::Read;
    if (abs(y-337)<=26 && abs(x-316)<=70 && d.eligible(now)) return Control::Warn;
  }
  return Control::None;
}

void tap(Control key, uint32_t now) {
  switch (key) {
    case Control::DemoOn: changeMode(Demo); break;
    case Control::Rescan:
      if (operating==Picker && devices.complete && !devices.failed && !confirmDevice &&
          live::requestSearch()) replaceDevices({});
      break;
    case Control::Adapter: changeMode(Picker); break;
    case Control::NextDevice: selection=(selection+1)%devices.count; break;
    case Control::Back:
      if (operating==Picker && confirmDevice) {
        confirmDevice=false;
        returnedToList=true;
        returnedAt=now;
      }
      break;
    case Control::Use:
    case Control::Connect:
      if (operating!=Picker || !devices.complete || devices.failed ||
          selection>=devices.count || selection>=16 || devices.duplicate[selection]) break;
      if (key==Control::Use) confirmDevice=true;
      else if (confirmDevice) changeMode(Vehicle,devices.names[selection]);
      break;
    case Control::ModeToggle: changeMode(chooseMode(operating!=Demo,live::target.name[0]!=0)); break;
    case Control::BoostToggle:
      toggle("boost",boost);
      snapshot.boost={};
      live::boostEnabled=boost;
      break;
    case Control::SpeedUnit: toggle("mph",units.mph); break;
    case Control::TempUnit: toggle("fahrenheit",units.fahrenheit); break;
    case Control::PressureUnit: toggle("bar",units.bar); break;
    case Control::DemoReset:
      if (operating==Demo && !snapshot.diag.busy) {
        demoCodes.cleared=false;
        action(Scan,now);
      }
      break;
    case Control::NextCode: ++codeIndex; break;
    case Control::Read: action(Scan,now); break;
    case Control::Warn: warning.arm(snapshot.diag,now); break;
    default: break;
  }
}

void dispatch(Contact event,int x,int y,uint32_t now) {
  bool first=!touch.stroke.active || now-touch.lastPoint>200;
  if (event==Contact::Lost || event==Contact::Gap) ++gaps;
  if (event==Contact::Up) ++lifts;
  if (event==Contact::EndHint) ++hints;
  Control previous=pressed;
  bool safe=reversible(previous,operating);
  bool pickerButton=previous==Control::Use || previous==Control::Connect;
  auto result=touch.update(event,x,y,now,warning,snapshot.diag,safe,pickerButton);
  if (event==Contact::Down && first) {
    ++presses;
    pressed=touch.candidate() ? controlAt(x,y,now) : Control::None;
  }
  // A press belongs to its original button. Moving off it cannot select
  // a neighboring button, even if the finger comes back before lifting.
  if (!touch.candidate() || (event==Contact::Down && controlAt(x,y,now)!=pressed))
    pressed=Control::None;
  if (previous!=pressed) {
    face::pressX=pressed==Control::None ? -1 : touch.stroke.x;
    face::pressY=pressed==Control::None ? -1 : touch.stroke.y;
    dirty=true;
  }
  if (result==Gesture::None) return;
  if (result==Gesture::Left || result==Gesture::Right) {
    if (operating==Picker) return; // consume the stroke without activating a control
    page=adjacent(page,result==Gesture::Left ? 1 : -1,boost);
    ++swipes;
  } else if (result==Gesture::Tap || result==Gesture::SoftTap) {
    if (previous==Control::None || previous!=controlAt(touch.lastX,touch.lastY,now)) return;
    bool soft=result==Gesture::SoftTap;
    if (soft && !safe) return;
    ++taps;
    if (soft) ++softTaps;
    if (previous==Control::DemoOn) pickerExit=soft ? 2 : 1;
    // A debounce fallback may leave Demo for browsing, never for a live session.
    if (soft && previous==Control::ModeToggle && operating==Demo) changeMode(Picker);
    else tap(previous,now);
  } else if (result==Gesture::Confirm) {
    action(Clear,now);
  }
  dirty=true;
}

void input() {
  int x=0, y=0;
  // IRQs always win. Limit speculative reads between interrupts so an
  // empty read/ACK cannot repeatedly race the controller's next report.
  bool poll=touch.stroke.active && !warning.open && !reversible(pressed,operating)
            && millis()-touch.lastPoint>=16;
  auto event=panel::touch(x,y,poll);
  dispatch(event,x,y,millis());
}

void loop() {
  console();
  static uint32_t last=0;
  if (operating!=Demo && live::screen) {
    uint32_t revision=snapshot.diag.revision, session=snapshot.diag.session;
    if (xQueueReceive(live::screen,&snapshot,0)==pdTRUE &&
        (revision!=snapshot.diag.revision || session!=snapshot.diag.session)) {
      notice=nullptr;
      codeIndex=0;
    }
  }
  if (operating==Picker && live::choices) {
    Devices next;
    if (xQueueReceive(live::choices,&next,0)==pdTRUE) replaceDevices(next);
  }
  input();
  uint32_t now=millis();
  if (operating==Demo && demoCodes.finish(snapshot.diag,now)) dirty=true;
  if (notice && now-noticeTime>1800) { notice=nullptr; dirty=true; }
  // Capture the first part of a drag or a quick lift before a blocking frame transfer.
  if (!warning.open && touch.stroke.active && !touch.stroke.fired &&
      now-touch.downTime<80) { delay(2); return; }
  if (!dirty && (operating==Picker || page==UNITS || now-last<(warning.open ? 70u : 120u))) { delay(4); return; }
  dirty=false;
  last=now;
  bool demo=operating==Demo;
  if (operating==Picker || warning.open) {
    face::frame=panel::pixels;
    memset(panel::pixels,0,466*466*2);
    if (operating==Picker) face::selection(devices,selection,confirmDevice);
    else face::warning(warning,touch.lastPoint,demo);
  } else {
    int values[6]={};
    const char *status=snapshot.status;
    if (demo) {
      float wave=(1-cosf(now*0.00055f))/2;
      values[RPM]=800+int(3500*wave);
      values[SPEED]=int(108*wave);
      values[COOLANT]=88+int(5*wave);
      values[INTAKE]=26-int(6*wave);
      values[BOOST]=int(150*wave)-60;
    } else {
      bool any=false;
      for (int i=0;i<4;++i) {
        values[i]=snapshot.samples[i].read(now);
        if (values[i]!=missing) any=true;
      }
      values[BOOST]=snapshot.boost.value(now);
      if (!any && !strcmp(status,"LIVE")) status="NO DATA";
    }
    const char *pressureStatus=!boost ? "OFF" : demo ? "DEMO" : snapshot.boost.status(now);
    face::draw(panel::pixels,page,values,status,units,boost,demo,pressureStatus,
               snapshot.diag,codeIndex,snapshot.diag.eligible(now),notice,now-demoCodes.start);
  }
  if (notice && (page==SETTINGS || page==UNITS) && operating!=Picker)
    face::label(notice,233,380,2,face::mint);
  if (!panel::show()) Serial.println("Display transfer failed");
}
