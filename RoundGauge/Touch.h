#pragma once
#include "Diagnostics.h"

namespace gauge {
enum class Contact { Idle, Down, Up, Gap, Lost, EndHint };
enum class Control { None, DemoOn, Rescan, NextDevice, Use, Back, Connect, ModeToggle, BoostToggle,
                     Adapter, SpeedUnit, TempUnit, PressureUnit, NextCode, DemoReset, Read, Warn };

enum class Gesture { None, Left, Right, Tap, Cancel, Confirm, SoftTap };

// A failed transaction or a malformed sample is never a release.
constexpr Contact decodeReport(const uint8_t (&r)[7], int &x, int &y) {
  if (r[0]==0xab) return Contact::Idle;
  // Some controllers finish with 0xff instead of a zero event. Treat this
  // only as a hint for reversible controls, never as a verified release.
  if (r[0]==0xff) return Contact::EndHint;
  if (r[6]!=0xab) return Contact::Gap;
  unsigned points=r[5]&127, event=r[0]&15;
  if (points>1 || (r[4]&0x80)) return Contact::Lost;
  if (event==0 || (event==6 && points==0)) return Contact::Up;
  if (event!=6) return Contact::Lost;
  x=465-(16*r[2]+(r[3]&15));
  y=16*r[1]+(r[3]>>4);
  return x<0 || x>=466 || y>=466 ? Contact::Lost : Contact::Down;
}

// Only reversible local controls and simulated code browsing can use
// debounce. Live diagnostics, connection and confirmation never use it.
constexpr bool reversible(Control key, Mode mode) {
  switch (key) {
    case Control::DemoReset:
    case Control::Read:
    case Control::Warn:
    case Control::NextCode: return mode==Demo;
    case Control::Back: return mode==Picker;
    case Control::DemoOn:
    case Control::Rescan:
    case Control::Adapter:
    case Control::NextDevice:
    case Control::BoostToggle:
    case Control::SpeedUnit:
    case Control::TempUnit:
    case Control::PressureUnit: return true;
    case Control::ModeToggle: return mode==Vehicle || mode==Demo;
    default: return false;
  }
}

struct Touch {
  Swipe stroke;
  uint32_t lastPoint = 0, downTime = 0;
  bool moved = false, suppressed = false, interrupted = false;

  bool gap = false, hint = false;
  uint32_t firstHint = 0;
  int lastX = 0, lastY = 0;

  constexpr bool candidate() const {
    return stroke.active && !stroke.fired && !moved && !interrupted && !suppressed;
  }

  constexpr Gesture update(Contact event, int x, int y, uint32_t now,
                           Confirmation &warning, const Diagnostics &diag, bool safe=false,
                           bool pickerButton=false) {
    if (warning.open) {
      // The confirmation owns all contacts until dismissed. No navigation,
      // ordinary tap debounce, or time without fresh points can complete it.
      suppressed = true;
      warning.check(diag, now);
      if (!warning.open) return Gesture::Cancel;
      bool stale = stroke.active && now-lastPoint>200;
      if (event==Contact::Up) {
        stroke.active=false;
        interrupted=false;
        if (warning.holding || warning.waitLift) {
          warning.stopAttempt(true);
          return Gesture::Cancel;
        }
        return Gesture::None;
      }
      // A fresh point on Cancel always wins, even after a stalled hold.
      bool cancel=event==Contact::Down && cancelTarget(x,y);
      if (warning.holding && !cancel && (stale || event==Contact::Gap ||
          event==Contact::Lost || event==Contact::EndHint)) {
        warning.stopAttempt(false);
        return Gesture::Cancel;
      }
      if (event!=Contact::Down) return Gesture::None;
      bool first=!stroke.active || stale;
      if (first) {
        stroke.active=true;
        stroke.fired=false;
        stroke.x=x; stroke.y=y;
        if (now-lastPoint>350) interrupted=false;
      }
      lastPoint=now;
      if (cancel) {
        warning={};
        return Gesture::Cancel;
      }
      if (warning.waitLift) return Gesture::None;
      if (!holdTarget(x,y) || interrupted) {
        warning.stopAttempt(false);
        return Gesture::Cancel;
      }
      // A new attempt starts only inside the rectangle. Drifting anywhere
      // within it is fine. Leaving it discards all elapsed time.
      if (warning.contact(first,true,now)) return Gesture::Confirm;
      return Gesture::None;
    }

    // Require two idle observations separated in time. A bus
    // failure, a held point, or the timeout alone can never commit a button.
    if (safe && candidate() && (event==Contact::Idle || event==Contact::EndHint)) {
      if (!hint) { hint=true; firstHint=now; }
      if (now-firstHint>=25 && now-lastPoint>=145 && now-lastPoint<=260 &&
          now-downTime<650) {
        stroke.active=false;
        interrupted=true; // consume the tail until real lift or a quiet interval
        return Gesture::SoftTap;
      }
    }
    // An empty controller report can precede a genuine lift. For Use and
    // Connect keep waiting for Up within the normal 200 ms stroke limit.
    // A hint alone never selects or connects. Actual bus gaps still count.
    if (event==Contact::EndHint) event=pickerButton ? Contact::Idle : Contact::Gap;
    // Expire the old stroke before accepting the next point.
    if (stroke.active && now-lastPoint > 200) {
      stroke.active = false;
      interrupted = true;
    }
    if (event == Contact::Gap || event == Contact::Lost) {
      if (stroke.active) {
        gap = true;
        if (event == Contact::Lost || (!safe && now-lastPoint > 100)) interrupted = true;
      }
      return Gesture::None;
    }
    if (event == Contact::Up) {
      bool tap = candidate() && now-downTime < 650 &&
                 (safe || !gap || now-lastPoint <= 100);
      stroke.active = false;
      interrupted = false;
      return tap ? Gesture::Tap : Gesture::None;
    }
    if (event == Contact::Idle)
      return Gesture::None;

    bool first = !stroke.active;
    if (first) {
      // Quarantine the tail of a timed-out stroke, not the next independent press.
      if (now-lastPoint > 350) interrupted = false;
      moved = gap = false;
      suppressed = false;
      downTime = now;
    }
    hint = false;
    if (!safe && gap && now-lastPoint > 100) interrupted = true;
    gap = false;
    lastX=x;
    lastY=y;
    int step = stroke.move(x,y);
    lastPoint = now;
    int dx = x-stroke.x, dy = y-stroke.y;
    constexpr int limit = 30;
    if (dx < -limit || dx > limit || dy < -limit || dy > limit) moved = true;
    if (!step || suppressed) return Gesture::None;
    return step > 0 ? Gesture::Left : Gesture::Right;
  }
};
} // namespace gauge
