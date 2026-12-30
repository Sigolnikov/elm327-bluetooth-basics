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
Swipe stroke;
const char *notice = nullptr;
uint32_t noticeTime = 0;
bool simulatedClear = false;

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
  bool ok = !name || prefs.putString("target",name)==strlen(name);
  if (ok) ok = prefs.putUChar("mode",next)==1;
  if (!ok) {
    prefs.putUChar("mode",Demo);
    Serial.println("Storage error");
  } else Serial.println("Saved. Restarting.");
  delay(150);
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
        if (!strcmp(line,"DEMO")) changeMode(Demo);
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
    saved = live::target.parse(prefs.getString("target","").c_str());
    uint8_t mode = prefs.getUChar("mode",saved ? Vehicle : Demo);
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
    devices.complete=true;
  }
}

void action(Action kind, uint32_t now) {
  auto &d=snapshot.diag;
  Ticket t{kind,d.session,d.revision,now};
  if (!d.accepts(t,now)) return;
  codeIndex=0;
  notice=nullptr;
  if (operating==Demo) {
    if (kind==Clear) simulatedClear=true;
    d.codes=Codes{};
    d.codes.valid=true;
    if (!simulatedClear) {
      d.codes.items[0]=0x0302;
      d.codes.items[1]=0x0171;
      d.codes.count=2;
    }
    d.message=simulatedClear ? "DEMO EMPTY" : "DEMO STORED";
    ++d.revision;
    d.scanned=now;
  } else if (operating==Vehicle && live::actions && xQueueSend(live::actions,&t,0)==pdTRUE) {
    message("REQUESTED");
  } else message("BUSY");
}

void toggle(const char *key, bool &option) {
  if (prefs.putBool(key,!option)) option=!option;
  else message("SAVE FAILED");
}

void tap(int x, int y, uint32_t now) {
  if (operating==Picker) {
    if (abs(y-355)<=26 && abs(x-233)<=124) changeMode(Demo);
    if (abs(y-290)<=26 && abs(x-233)<=143) changeMode(Picker);
    if (devices.count && abs(y-223)<=26) {
      if (abs(x-150)<=74) selection=(selection+1)%devices.count;
      if (abs(x-316)<=74 && !devices.duplicate[selection]) changeMode(Vehicle,devices.names[selection]);
    }
  } else if (page==SETTINGS && abs(x-233)<=140) {
    if (abs(y-145)<=26) changeMode(chooseMode(operating!=Demo,live::target.name[0]!=0));
    if (abs(y-210)<=26) {
      toggle("boost",boost);
      snapshot.boost={};
      live::boostEnabled=boost;
    }
    if (abs(y-303)<=26) changeMode(Picker);
  } else if (page==UNITS && abs(x-233)<=158) {
    if (abs(y-172)<=26) toggle("mph",units.mph);
    if (abs(y-248)<=26) toggle("fahrenheit",units.fahrenheit);
    if (abs(y-324)<=26) toggle("bar",units.bar);
  } else if (page==CODES) {
    auto &d=snapshot.diag;
    if (abs(y-238)<=26 && abs(x-233)<=122 && d.codes.count>1) ++codeIndex;
    if (abs(y-337)<=26 && abs(x-150)<=70) action(Scan,now);
    if (abs(y-337)<=26 && abs(x-316)<=70) warning.arm(d,now);
  }
}

void input(uint32_t now) {
  static uint32_t lastPoint=0, downTime=0;
  static bool moved=false, suppressed=false;
  int x=0,y=0;
  auto event=panel::touch(x,y,stroke.active);
  bool modal=warning.open;
  warning.check(snapshot.diag,now);
  if (modal && !warning.open) suppressed=true;
  if (event==panel::Lost || (stroke.active && now-lastPoint>200)) {
    if (stroke.active) warning={};
    stroke.active=false;
    return;
  }
  if (event==panel::Idle) return;
  if (event==panel::Up) {
    if (stroke.active && !suppressed && !moved && !stroke.fired && now-downTime<650)
      tap(stroke.x,stroke.y,now);
    if (warning.holding) warning={};
    stroke.active=false;
    dirty=true;
    return;
  }
  bool first=!stroke.active;
  if (first) { moved=false; suppressed=warning.open; downTime=now; }
  int step=stroke.move(x,y);
  lastPoint=now;
  if (abs(x-stroke.x)>18 || abs(y-stroke.y)>18) moved=true;
  if (warning.open) {
    bool inside=!moved && abs(x-233)<=124 && abs(y-367)<=26;
    if (warning.contact(first,inside,now)) action(Clear,now);
    if (!warning.open) dirty=true;
    return;
  }
  if (step && !suppressed && operating!=Picker) {
    page=adjacent(page,step,boost);
    dirty=true;
  }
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
  if (operating==Picker && live::choices && xQueueReceive(live::choices,&devices,0)==pdTRUE)
    dirty=true;
  uint32_t now=millis();
  input(now);
  if (!dirty && now-last<120) { delay(4); return; }
  dirty=false;
  last=now;
  if (now-noticeTime>1800) notice=nullptr;
  bool demo=operating==Demo;
  if (operating==Picker || warning.open) {
    face::frame=panel::pixels;
    memset(panel::pixels,0,466*466*2);
    if (operating==Picker) face::selection(devices,selection);
    else face::warning(warning.holding ? now-warning.started : 0,demo);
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
               snapshot.diag,codeIndex,snapshot.diag.eligible(now),notice);
  }
  if (!panel::show()) Serial.println("Display transfer failed");
}
