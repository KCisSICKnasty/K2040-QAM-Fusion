#include "ShortcutCapturePolicy.h"
#include <cassert>
using namespace k2040::fusion_qam;
int main() {
    PadCapture p;
    assert(!p.step(1)); assert(!p.step(0)); // activation A is ignored
    assert(!p.step(4)); assert(p.step(0) == "X");
    assert(!p.step(0)); assert(!p.step(16)); assert(!p.step(20));
    assert(!p.step(16)); assert(p.step(0) == "LB+X");
    assert(!p.step(0)); assert(!p.step(2)); assert(p.step(0) == "B");
    assert(!p.step(0)); assert(!p.step(3)); assert(!p.step(0)); // ambiguous simultaneous chord
    assert(!p.step(8)); assert(p.step(0) == "Y");
    assert(!p.step(0)); assert(!p.step(16)); assert(!p.step(20)); assert(!p.step(52)); assert(!p.step(0));
    assert(!p.step(64)); assert(p.step(0) == "LT");
    assert(KeyboardChord('K',1)=="Shift+K");
    assert(KeyboardChord('K',3)=="Ctrl+Shift+K");
    assert(KeyboardChord(259,4)=="Alt+Mouse4");
    assert(KeyboardChord(119,0)=="F8");
    assert(!KeyboardChord(114,0)); // F3 settings reservation
    assert(!KeyboardChord(0,0)); assert(!KeyboardChord('K',8));
}
