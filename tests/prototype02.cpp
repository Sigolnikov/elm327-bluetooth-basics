#include "../RoundGauge/Options.h"
using namespace gauge;

constexpr Reply reply(const char *text) {
  Reply r;
  while (*text) r.push(*text++);
  return r;
}
constexpr bool same(const char *a, const char *b) {
  while (*a && *a == *b) { ++a; ++b; }
  return *a==*b;
}
constexpr bool code(uint16_t word, const char *text) {
  char out[6]={};
  formatCode(word,out);
  return same(out,text);
}
static_assert(code(0x0302,"P0302") && code(0xD016,"U1016"), "P and U");
static_assert(code(0x4abc,"C0ABC") && code(0x8123,"B0123"), "C and B");
static_assert(protocol(reply("A6\r>"))==Can && protocol(reply("9>"))==Can, "CAN");
static_assert(protocol(reply("A3>"))==Legacy && protocol(reply("5>"))==Legacy, "legacy");
static_assert(protocol(reply("A0>"))==Unknown && protocol(reply("6\r3>"))==Unknown, "ambiguous");
constexpr auto can=stored(reply("43 02 03 02 01 71\r43 01 D0 16\r4300>"),Can);
static_assert(can.valid && can.count==3 && can.items[2]==0xd016, "multiple modules");
constexpr auto multi=stored(reply("008\r0:43 03 03 02 01 71\r1:C1 23\r43010302>"),Can);
static_assert(multi.valid && multi.count==3 && multi.items[2]==0xc123, "numbered CAN and duplicate");
constexpr auto old=stored(reply("43 03 02 01 71 00 00\r43 D0 16 00 00 00 00>"),Legacy);
static_assert(old.valid && old.count==3 && old.items[0]==0x302, "legacy padded");
static_assert(stored(reply("4300>"),Can).valid && !stored(reply("4300>"),Can).count, "CAN empty");
static_assert(stored(reply("43000000000000>"),Legacy).valid, "legacy empty");
static_assert(!stored(reply("NO DATA>"),Can).valid, "no data is not empty");
static_assert(!stored(reply("4300>"),Unknown).valid, "require protocol");
static_assert(!stored(reply("4300>"),Legacy).valid, "truncated legacy");
static_assert(!stored(reply("43010302\r7F0311>"),Can).valid, "mixed negative");
static_assert(!stored(reply("43020302>"),Can).valid, "bad count");
static_assert(!stored(reply("43010000>"),Can).valid, "zero entry");
static_assert(!stored(reply("008\r0:430303020171\r2:D016>"),Can).valid, "wrong frame");
static_assert(!stored(reply("008\r0:430303020171>"),Can).valid, "incomplete");
static_assert(!stored(reply("4300"),Can).valid, "prompt");
static_assert(allLines(reply("44\r44>"),"44"), "positive clear");
static_assert(!allLines(reply("44\r7F 04 22>"),"44") && !allLines(reply("OK>"),"44"), "invalid ACK");

constexpr Ticket permit{Clear,7,9,500};
constexpr auto zero=reply("410D00>");
constexpr auto stopped=reply("410C0000>");
constexpr Diagnostics scanned{can,7,9,200,"STORED",false};
static_assert(scanned.accepts(permit,700), "new ticket");
static_assert(!Diagnostics{}.accepts(permit,700), "not connected");
static_assert(!scanned.accepts({Clear,6,9,500},700), "reconnected");
static_assert(!scanned.accepts({Clear,7,8,500},700), "consumed");
static_assert(!scanned.accepts(permit,2000), "expired");
static_assert(!scanned.eligible(60200), "old scan");
static_assert(!Diagnostics{{},7,9,200,"",false}.eligible(500), "no codes");
static_assert(authorize(Vehicle,true,permit,7,1500,zero,stopped), "fresh zero readings");
static_assert(!authorize(Demo,true,permit,7,1500,zero,stopped), "demo cannot transmit");
static_assert(!authorize(Picker,true,permit,7,1500,zero,stopped), "picker cannot transmit");
static_assert(!authorize(Vehicle,true,{Scan,7,9,500},7,1500,zero,stopped), "scan cannot clear");
static_assert(!authorize(Vehicle,false,permit,7,1500,zero,stopped), "disconnect");
static_assert(!authorize(Vehicle,true,permit,8,1500,zero,stopped), "session changed");
static_assert(!authorize(Vehicle,true,permit,7,3500,zero,stopped), "late preflight");
static_assert(!authorize(Vehicle,true,permit,7,1500,reply("410D01>"),stopped), "moving");
static_assert(!authorize(Vehicle,true,permit,7,1500,zero,reply("410C0001>")), "fractional rpm");
static_assert(!authorize(Vehicle,true,permit,7,1500,zero,reply("NO DATA>")), "unknown rpm");
static_assert(!authorize(Vehicle,true,permit,7,1500,reply("410D00\r410D10>"),stopped), "mixed speed");
constexpr bool holds() {
  Confirmation c;
  if (c.contact(true,true,500)) return false;
  c.arm(scanned,500);
  if (c.contact(false,true,4000) || c.contact(true,true,4100)) return false;
  if (c.contact(false,true,7099) || !c.contact(false,true,7100)) return false;
  if (c.contact(false,true,7200)) return false;
  c.arm(scanned,8000);
  c.contact(true,true,8100);
  if (c.contact(false,false,9000) || c.contact(false,true,12000)) return false;
  c.arm(scanned,13000);
  c.check({},14000);
  if (c.open) return false;
  c.arm(scanned,15000);
  c.check(scanned,30000);
  return !c.open;
}
static_assert(holds(), "new contact, cancel, expiry, lost link and single fire");

static_assert(chooseMode(false,false)==Picker && chooseMode(false,true)==Vehicle, "explicit name selection");
static_assert(chooseMode(true,true)==Demo, "saved adapter does not force live");
static_assert(adjacent(QUAD,1,false)==CODES && adjacent(CODES,-1,false)==QUAD, "skip boost");
static_assert(adjacent(QUAD,1,true)==BOOST && adjacent(RPM,-1,true)==UNITS, "wrap");
static_assert(reply("410B96>").decode(manifold)==150 && reply("413364>").decode(barometer)==100, "absolute kPa");
static_assert(pressure({150,20},{100,21},22)==50 && pressure({50,20},{100,21},22)==-50, "signed");
static_assert(pressure({255,20},{100,21},22)==missing && pressure({0,20},{100,21},22)==missing, "limits");
static_assert(pressure({150,20},{100,21},2020)==missing && pressure({150,20},{},22)==missing, "no estimate");
static_assert(bitmap(reply("410000200000>"),false)==Supported, "MAP mask");
static_assert(bitmap(reply("412000002000>"),true)==Supported, "BARO mask");
static_assert(bitmap(reply("412000000000>"),true)==Unsupported, "unsupported");
static_assert(bitmap(reply("NO DATA>"),false)==Unchecked, "unknown");
static_assert(same(BoostData{}.status(20),"WAITING FOR DATA"), "waiting");
static_assert(same(BoostData{{},{},Unsupported}.status(20),"MAP UNSUPPORTED"), "not supported");
static_assert(same(BoostData{{55,10},{missing,11},Unchecked,Unchecked,true}.status(50),"BARO MISSING"), "missing");
static_assert(same(BoostData{{255,10},{100,11},Supported,Supported,true}.status(50),"OUT OF RANGE"), "saturation");
static_assert(same(BoostData{{55,10},{100,11},Supported,Supported,true}.status(2050),"STALE"), "old pair");
constexpr Units us{true,true,false}, metric{false,false,true};
static_assert(us.convert(SPEED,100)==62 && us.convert(SPEED,255)==158, "mph");
static_assert(us.convert(COOLANT,90)==194 && us.convert(INTAKE,-40)==-40, "Fahrenheit");
static_assert(us.convert(INTAKE,215)==419 && metric.convert(INTAKE,-10)==-10, "extremes");
static_assert(us.convert(BOOST,100)==145 && us.convert(BOOST,-50)==-73, "tenths psi");
static_assert(metric.convert(BOOST,-50)==-50 && metric.convert(SPEED,100)==100, "hundredths bar");
static_assert(us.convert(INTAKE,missing)==missing && us.convert(BOOST,missing)==missing, "dashes");
