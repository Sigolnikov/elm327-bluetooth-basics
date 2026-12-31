"""Replay poll timing, IRQ priority and redraw decisions without I2C or a real display."""
from pathlib import Path
import tempfile, subprocess, sys
root=Path(__file__).resolve().parents[1]/"RoundGauge"
panel=(root/"Panel.h").read_text()
sketch=(root/"RoundGauge.ino").read_text()
begin=panel.index("  static uint32_t seen", panel.index("Contact touch("))
guard=panel[begin:panel.index("  constexpr uint8_t addr",begin)]
guard=guard.replace("static uint32_t seen = 0;", "").replace("static uint32_t lastRead = 0;", "")
guard=guard.replace("return Contact::Idle;", "return false;")
poll=sketch[sketch.index("  bool poll="):sketch.index("  auto event=panel::touch")]
redraw=sketch[sketch.index("  if (!warning.open && touch.stroke.active"):sketch.index("  if (!dirty &&")]
redraw=redraw.replace("{ delay(2); return; }","return true;")
source=r'''
#include "Touch.h"
using namespace gauge;
struct Test {
  uint32_t seen=0,lastRead=0,edges=0,clock=0;
  Touch touch;
  Confirmation warning;
  Mode operating=Picker;
  Control pressed=Control::Use;
  bool high=true;
  int irq=0;
  constexpr bool digitalRead(int)const{return high;}
  constexpr uint32_t millis()const{return clock;}
  constexpr bool readAt(uint32_t ms){
    clock=ms;
''' + poll + "    bool active=poll;\n" + guard + r'''
    return true;
  }
  constexpr bool postpone(uint32_t now) const {
''' + redraw + r'''
    return false;
  }
};
constexpr bool test(){
  Test t;
  if(t.readAt(50))return false;
  ++t.edges;
  if(!t.readAt(55))return false;
  t.touch.stroke.active=true;t.touch.lastPoint=55;t.touch.downTime=55;
  if(t.readAt(56)||t.readAt(70)||!t.readAt(71)||t.readAt(86))return false;
  ++t.edges;
  if(!t.readAt(86)||t.readAt(87))return false;
  t.high=false;
  if(!t.readAt(88))return false;
  t.high=true;
  t.pressed=Control::DemoOn;
  if(t.readAt(120)||!t.postpone(134)||t.postpone(135))return false;
  t.touch.stroke.fired=true;
  if(t.postpone(75))return false;
  t.touch.stroke.fired=false;t.pressed=Control::Connect;t.warning.open=true;
  if(t.postpone(75)||t.readAt(144))return false;
  ++t.edges;
  return t.readAt(145);
}
static_assert(test(),"D1 IRQ priority, 16 ms floor, 80 ms deferral and warning exclusion");
constexpr bool wraps(){
  Test t;t.touch.stroke.active=true;
  t.lastRead=t.touch.lastPoint=t.touch.downTime=0xfffffff8u;
  return !t.readAt(7) && t.readAt(8) && t.postpone(71) && !t.postpone(72);
}
static_assert(wraps(),"millis rollover");
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/"timing.cpp"
    path.write_text(source)
    subprocess.run([sys.argv[1] if len(sys.argv)>1 else "g++","-std=c++17",
                    "-Wall","-Wextra","-pedantic-errors","-I",str(root),
                    "-fsyntax-only",str(path)],check=True)
print("2 timing assertions passed including IRQ, redraw, warning and rollover")
