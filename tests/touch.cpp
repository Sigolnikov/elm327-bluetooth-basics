#include "../RoundGauge/Touch.h"

namespace {
using namespace gauge;
using C = Contact;
using G = Gesture;

struct Trace {
  Touch input;
  Confirmation warning;
  Diagnostics diag;
  unsigned left=0, right=0, taps=0, confirms=0, cancels=0;

  constexpr void arm() {
    diag.codes.valid=true;
    diag.codes.count=1;
    diag.session=1;
    warning.arm(diag,0);
  }
  constexpr void point(uint32_t time, int x, C event=C::Down, int y=220) {
    auto g=input.update(event,x,y,time,warning,diag);
    left+=g==G::Left;
    right+=g==G::Right;
    taps+=g==G::Tap;
    confirms+=g==G::Confirm;
    cancels+=g==G::Cancel;
  }
  constexpr bool clean() const { return taps==0 && confirms==0; }
};

constexpr Trace split(C gap) {
  Trace t;
  t.point(0,320);
  t.point(25,285);
  t.point(30,0,gap);
  t.point(50,245);
  t.point(75,210);
  t.point(90,0,C::Up);
  return t;
}
static_assert(split(C::Idle).left==1, "idle report between points");
static_assert(split(C::Lost).left==1, "recover after short read, failed ACK or invalid trailer");
static_assert(split(C::Lost).clean(), "no action on release after gap");

constexpr Trace afterTurn() {
  Trace t;
  t.point(0,330);
  t.point(30,260);
  t.point(38,0,C::Lost);
  t.point(53,230);
  t.point(87,155);
  t.point(99,0,C::Up);
  return t;
}
static_assert(afterTurn().left==1 && afterTurn().clean(), "no double turn or destination tap");
static_assert(afterTurn().cancels==0, "no redundant redraw on lift");

constexpr Trace repeated(C between) {
  Trace t;
  for (int ms=0; ms<=180; ms+=4)
    t.point(ms,330-ms,ms%12 ? between : C::Down);
  t.point(190,0,C::Up);
  return t;
}
static_assert(repeated(C::Lost).left==1 && repeated(C::Lost).clean(), "gaps every poll");
static_assert(repeated(C::Idle).left==1, "repeated idle frames");

constexpr Trace reverse(bool lift) {
  Trace t;
  for (int n=0;n<6;++n) {
    for (int j=0;j<10;++j)
      t.point(n*130+j*12,n%2 ? 150+j*20 : 330-j*20);
    if (lift) t.point(n*130+120,0,C::Up);
  }
  return t;
}
static_assert(reverse(true).left==3 && reverse(true).right==3, "six alternating swipes");
static_assert(reverse(false).left==1 && !reverse(false).right, "one turn per contact");

constexpr Trace missingLift(bool idle) {
  Trace t;
  t.point(0,330);
  t.point(30,250);
  if (idle) t.point(235,0,C::Idle);
  t.point(240,150);
  t.point(270,220);
  t.point(300,0,C::Up);
  return t;
}
static_assert(missingLift(false).right==1, "keep first point after timeout");
static_assert(missingLift(true).right==1 && missingLift(true).clean(), "recover after missing lift");

constexpr Trace button(C gap, unsigned release) {
  Trace t;
  t.point(0,150,C::Down,337);
  t.point(40,0,gap);
  t.point(release,0,C::Up);
  return t;
}
static_assert(button(C::Idle,80).taps==1, "clean tap");
static_assert(button(C::Idle,210).clean(), "silence cannot tap");
static_assert(button(C::Lost,80).clean(), "interrupted scan cannot tap");

constexpr Trace broken() {
  Trace t;
  t.point(0,316,C::Down,337);
  t.point(5,0,C::Lost);
  t.point(250,316,C::Down,337);
  t.point(290,0,C::Up);
  return t;
}
static_assert(broken().clean(), "late tail cannot become a clear tap");

constexpr Trace hold(int fault) {
  Trace t;
  t.arm();
  for (int ms=100;ms<=3400;ms+=100) {
    if (ms==1600 && fault==1) t.point(ms,0,C::Lost);
    else if (ms==1600 && fault==2) t.point(ms,0,C::Up);
    else if (ms==1600 && fault==3) t.point(ms,50,C::Down,250);
    else if (fault==4 && ms>=1600 && ms<1900) t.point(ms,0,C::Idle);
    else {
      if (ms==1600 && fault==5) ++t.diag.session;
      t.point(ms,233,C::Down,250);
    }
  }
  t.point(3500,0,C::Up);
  return t;
}
static_assert(hold(0).confirms==1 && !hold(0).taps, "one uninterrupted confirmation");
static_assert(hold(1).clean() && hold(1).cancels>=1, "cancel hold on loss");
static_assert(hold(2).confirms==0, "early lift never confirms");
static_assert(hold(3).clean(), "movement cancels");
static_assert(hold(4).clean(), "stale hold cancels");
static_assert(hold(5).clean(), "reconnect cancels");
} // namespace
