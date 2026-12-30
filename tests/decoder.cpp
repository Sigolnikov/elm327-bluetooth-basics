// Compile with a C++14 compiler. Each failed expectation is a compile error.
#include "../Elm327Ble/ElmReply.h"

constexpr elm::Reply feed(const char *s, elm::Reply r = {}) {
  while (*s) r.add(*s++);
  return r;
}

constexpr auto first = feed("010C\rSEARCHING...\r\n41 0C 0B");
constexpr auto complete = feed(" B8\r>", first);
static_assert(first.raw(0x0C) == -1, "wait for the prompt");
static_assert(elm::rpm(complete.raw(0x0C)) == 750.0f, "split RPM reply");
static_assert(elm::coolantC(feed("41 05 82\r>").raw(5)) == 90, "warm coolant");
static_assert(elm::coolantC(feed("41051e>").raw(5)) == -10, "below freezing");
static_assert(elm::rpm(feed("410c0001>").raw(12)) == 0.25f, "fractional RPM");
static_assert(feed("41 0C 00 00\r>").raw(12) == 0, "engine stopped");
static_assert(feed("NO DATA\r>").raw(5) == -1, "no data is not zero");
static_assert(feed("410582\r>").raw(12) == -1, "wrong PID");
static_assert(feed("41 0C 0B\r>").raw(12) == -1, "truncated");
static_assert(feed("41 05 GG\r>").raw(5) == -1, "non-hex");
static_assert(feed("41 05 82 00>").raw(5) == -1, "extra byte");
static_assert(feed("41 05 82\r41 05 83\r>").raw(5) == 130, "first matching line");

constexpr elm::Reply tooLong() {
  auto r = feed("41 05 82\r");
  for (int i = 0; i < 256; ++i) r.add(' ');
  r.add('>');
  return r;
}
static_assert(tooLong().overflow && tooLong().raw(5) == -1, "overflow");

// Keep the prompt outside the 255-byte text budget.
constexpr elm::Reply atLimit() {
  auto r = feed("410582\r");
  while (r.used < 255) r.add(' ');
  r.add('>');
  return r;
}
static_assert(atLimit().raw(5) == 130, "full buffer with prompt");
static_assert(feed("7E8 03 41 05 82>").raw(5) == -1, "header present");
static_assert(feed("410582>410583>").raw(5) == 130, "stop at first prompt");
static_assert(feed("410CFFFF>").raw(12) == 65535, "maximum RPM bytes");
static_assert(feed("4105\r82>").raw(5) == -1, "do not join separate lines");
