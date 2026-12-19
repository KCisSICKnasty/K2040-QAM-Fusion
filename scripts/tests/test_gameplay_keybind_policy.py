"""Owner-side gameplay chord validation independent of MCM and CEF."""
from pathlib import Path
import subprocess
import tempfile
import shutil
import unittest
ROOT=Path(__file__).resolve().parents[2]
class GameplayKeyPolicy(unittest.TestCase):
    def test_native_keybind_conversion_and_rejection(self):
        cxx=shutil.which('g++') or shutil.which('clang++')
        self.assertIsNotNone(cxx)
        source=r"""
#include "GameplayKeybindPolicy.h"
#include "FusionInputModifierPolicy.h"
#include <cassert>
#include <utility>
using namespace k2040::gameplay_keys;
using namespace k2040::input_modifiers;
int main() {
 assert(ModifierBit(16)==1&&ModifierBit(160)==1&&ModifierBit(161)==1);
 assert(ModifierBit(17)==2&&ModifierBit(162)==2&&ModifierBit(163)==2);
 assert(ModifierBit(18)==4&&ModifierBit(164)==4&&ModifierBit(165)==4);
 assert(Relevant(162,2)&&!Relevant(162,1)&&!Relevant(67,7));
 ModifierState keys;
 assert(keys.Current()==0);
 keys.Update(162,true); assert(keys.Current()==2);
 keys.Update(163,true); keys.Update(162,false); assert(keys.Current()==2);
 keys.Update(163,false); assert(keys.Current()==0);
 keys.Update(160,true); keys.Update(161,true); keys.Update(160,false);
 assert(keys.Current()==1);
 keys.Update(161,false); assert(keys.Current()==0);
 keys.Update(165,true); assert(keys.Current()==4);
 keys.Replace(3); assert(keys.Current()==3);
 keys.Replace(0); assert(keys.Current()==0);
 keys.Reset(); assert(keys.Current()==0);
 assert(Valid("Shift+K")&&Valid("Ctrl+Shift+K")&&Valid("Unbound"));
 assert(Valid("Mouse4")&&Valid("F12")&&Valid("Alt+F1"));
 for(auto invalid:{"F3","F03","F003","F0000003","Ctrl+Ctrl+K","Ctrl++K","K+Alt","",
                    "Mouse6","F13","Ctrl+Shift","Shift+Shift+K","K+"})
  assert(!Valid(invalid));
 assert(Valid("Ctrl+F03")&&Valid("F01")&&Valid("Alt+F012"));
 assert(ToKeycode("F03")==std::make_pair(0u,0u));
 assert(ToKeycode("Ctrl+F03")==std::make_pair(114u,2u));
 assert(ToKeycode("F01")==std::make_pair(112u,0u));
 assert(ToKeycode("Unbound")==std::make_pair(0u,0u));
 assert(ToKeycode("Ctrl+Shift+K")==std::make_pair(75u,3u));
 assert(ToKeycode("Shift+F12")==std::make_pair(123u,1u));
 assert(ToKeycode("Mouse4")==std::make_pair(259u,0u));
 assert(Valid("OEM1")&&Valid("Shift+OEM_PLUS")&&Valid("Ctrl+OEM7"));
 assert(Valid("OEM_1")&&Valid("Shift+OEM_7"));
 assert(ToKeycode("OEM_1")==std::make_pair(186u,0u));
 assert(ToKeycode("Shift+OEM_7")==std::make_pair(222u,1u));
 assert(ToKeycode("OEM1")==std::make_pair(186u,0u));
 assert(ToKeycode("Shift+OEM_PLUS")==std::make_pair(187u,1u));
 assert(ToKeycode("Ctrl+OEM7")==std::make_pair(222u,2u));
 for(const auto& oem:OemKeys) {
  assert(Valid(oem.name));
  assert(ToKeycode(oem.name)==std::make_pair(oem.virtualKey,0u));
  assert(FromKeycode(oem.virtualKey,0)==oem.name);
 }
 assert(FromKeycode(75,3)=="Ctrl+Shift+K");
 assert(FromKeycode(186,0)=="OEM_1");
 assert(FromKeycode(187,1)=="Shift+OEM_PLUS");
 assert(FromKeycode(222,2)=="Ctrl+OEM_7");
 assert(FromKeycode(259,0)=="Mouse4");
 assert(FromKeycode(66,3)=="Ctrl+Shift+B");
 assert(FromKeycode(114,0).empty());
 assert(FromKeycode(222,0)=="OEM_7");
}
"""
        temp_root = ROOT.parents[1] / "QA" / "native-tests"
        temp_root.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='gameplay-binding-',
                                         dir=temp_root) as t:
            test=Path(t)/'test.cpp'
            output=Path(t)/'test'
            test.write_text(source)
            built=subprocess.run([cxx,'-std=c++23','-Wall','-Wextra','-Werror',
                                 '-I',str(ROOT/'include'),str(test),'-o',str(output)],
                                 capture_output=True,text=True,timeout=40)
            self.assertEqual(built.returncode,0,built.stderr[-1500:])
            run=subprocess.run([str(output)],capture_output=True,text=True,timeout=8)
            self.assertEqual(run.returncode,0,run.stderr[-800:])
if __name__=='__main__':unittest.main()
