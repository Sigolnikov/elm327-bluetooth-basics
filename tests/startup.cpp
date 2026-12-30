// A scripted adapter exercises the same startup logic as the sketch.
#include "../Elm327Ble/ElmStartup.h"

constexpr elm::Reply response(const char *s) {
  elm::Reply r;
  while (*s) r.add(*s++);
  return r;
}

constexpr bool startupScript() {
  elm::Startup s;
  auto delayed = response("ATD\r\r\nOK\r\n");
  s.accept(delayed);
  if (s.step != 0 || s.failed) return false;
  delayed.add('>');
  s.accept(delayed);
  s.accept(response("ATE0\rOK\r>"));
  s.accept(response("ATL0\rOK>"));
  s.accept(response("ATH0\rOK>"));
  s.accept(response("ATSP0\rOK>"));
  return !s.failed && s.step == 5 && !s.next();
}

constexpr bool failsClosed() {
  elm::Startup s;
  s.accept(response("OK>"));
  s.accept(response("?\r>"));
  s.accept(response("OK>"));
  return s.failed && s.step == 1 && !s.next();
}

static_assert(startupScript(), "wait for prompt and follow command order");
static_assert(failsClosed(), "stop after rejected command");
static_assert(elm::acknowledged("ATH0", response("\r OK \r>")), "echo off");
static_assert(!elm::acknowledged("ATH0", response("ATD\rOK>")), "wrong echo");
static_assert(!elm::acknowledged("ATD", response("ERROR\rOK>")), "mixed response");
static_assert(!elm::acknowledged("ATD", response(">")), "empty reply");
static_assert(!elm::acknowledged("ATD", response("OK\r")), "missing prompt");
