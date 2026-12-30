#include "../RoundGauge/Gauge.h"
using namespace gauge;

constexpr Reply feedGauge(const char *text, Reply r = {}) {
  while (*text) r.push(*text++);
  return r;
}

constexpr auto part = feedGauge("010C\rSEARCHING...\r41 0C 0B B8\r");
static_assert(part.decode(RPM) == missing, "prompt required");
static_assert(feedGauge(">",part).decode(RPM) == 750, "split reply");
static_assert(feedGauge("410C0000>").decode(RPM) == 0, "engine stopped");
static_assert(feedGauge("410Cffff>").decode(RPM) == 16384, "round to nearest");
static_assert(feedGauge("41 0D 64>").decode(SPEED) == 100, "km/h");
static_assert(feedGauge("410582>").decode(COOLANT) == 90, "coolant");
static_assert(feedGauge("41 0f 1e>").decode(INTAKE) == -10, "cold intake");
static_assert(feedGauge("410F00>").decode(INTAKE) == -40, "minimum temperature");
static_assert(feedGauge("NO DATA\r>").decode(SPEED) == missing, "unsupported");
static_assert(feedGauge("7E8 03 41 0D 64>").decode(SPEED) == missing, "headers");
static_assert(feedGauge("410DFF\r410F39\r410F40>").decode(INTAKE) == 17, "first match");
static_assert(feedGauge("410D00FF>").decode(SPEED) == missing, "excess");
static_assert(feedGauge("410DGG>").decode(SPEED) == missing, "invalid");
static_assert(feedGauge("410C01>").decode(RPM) == missing, "short");
static_assert(feedGauge("ATD\r\rOK\r\n>").ok("ATD"), "echo accepted");
static_assert(feedGauge("OK\r>").ok("ATSP0"), "no echo");
static_assert(!feedGauge("ATD\rOK>").ok("ATE0"), "wrong echo");
static_assert(!feedGauge("?\rOK>").ok("ATD"), "mixed");
static_assert(!feedGauge("OK\r").ok("ATD"), "wait");
static_assert(!feedGauge("OK\rOK>").ok("ATD"), "duplicate OK");
constexpr bool overflow() {
  auto r = feedGauge("410D64\r");
  for (int i = 0; i < 768; ++i) r.push(' ');
  r.push('>');
  return r.lost && r.decode(SPEED) == missing;
}
static_assert(overflow(), "reject partial results");
static_assert(Sample{0,100}.read(5099) == 0, "fresh zero");
static_assert(Sample{0,100}.read(5100) == missing, "stale");
static_assert(Sample{1,0xfffffff0u}.read(20) == 1, "timer wrap");
static_assert(Target{}.parse("Example BLE"), "default profile");
static_assert(Target{}.parse("Example BLE|FFE0|FFE1|FFE1"), "shared characteristic");
static_assert(Target{}.parse("BLE|0000fff0-0000-1000-8000-00805f9b34fb|FFF2|FFF1"), "full UUID");
static_assert(!Target{}.parse("  "), "blank name");
static_assert(!Target{}.parse("BLE|FFF0|FFF2"), "incomplete");
static_assert(!Target{}.parse("BLE|FFF0|FFF2|ZZZZ"), "bad hex");
static_assert(!Target{}.parse("BLE|FFF0|FFF2|FFF1|"), "extra fields");
constexpr bool gestures() {
  Swipe s;
  if (s.move(300,220) || s.move(290,220)) return false;
  if (s.move(220,224) != 1 || s.move(100,224)) return false;
  s.active = false;
  if (s.move(120,215) || s.move(230,225) != -1) return false;
  s.active = false;
  return !s.move(180,120) && !s.move(260,300);
}
static_assert(gestures(), "one page per horizontal gesture");
