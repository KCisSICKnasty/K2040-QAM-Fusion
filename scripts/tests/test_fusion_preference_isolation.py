"""Verify real shared preference code in both renderer configurations."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class FusionPreferenceIsolation(unittest.TestCase):
    def compiler(self):
        compiler = shutil.which("g++") or shutil.which("clang++")
        self.assertIsNotNone(compiler, "Native C++ compiler required")
        return compiler

    def test_ini_creation_and_read_only_legacy_migration(self):
        # Compile and execute the real INI reader/writer with a no-op logger,
        # in a disposable game-shaped directory, never in a game install.
        code = r'''
#include "Settings.h"
#include "Logger.h"
#include <cassert>
#include <fstream>
#include <iterator>
namespace k2040::log {
    void Info(std::string_view) {}
    void Warn(std::string_view) {}
}
std::string read() {
    std::ifstream in(k2040::GetIniPath());
    return {std::istreambuf_iterator<char>(in), {}};
}
int main() {
    auto settings = k2040::LoadSettings();
    auto initial = read();
#ifdef K2040_QAM_FUSION
    assert(settings.openMenuHotkey == "Mouse4");
    for(auto key:{"OpenMenuBuilder=", "UseGameUIColor=", "ShowControlHints=", "AEAutoReequipAfterApply="})
        assert(initial.find(key)==std::string::npos);
#else
    assert(settings.openMenuHotkey == "Shift+K");
    for(auto key:{"OpenMenuBuilder=", "UseGameUIColor=", "ShowControlHints=", "AEAutoReequipAfterApply="})
        assert(initial.find(key)!=std::string::npos);
#endif
    const std::string old="[Hotkeys]\nOpenMenu=Ctrl+M\nOpenMenuBuilder=Ctrl+M\n[UI]\nUseGameUIColor=false\nScale=1.2\nPositionX=0.3\nShowControlHints=true\nHideBracketedText=true\n[Behavior]\nCloseAfterApply=true\nAEAutoReequipAfterApply=true\n[Runtime]\nMenuSource=GeneratedOnly\nAllowNoLooseModOptions=false\n";
    {std::ofstream out(k2040::GetIniPath());out<<old;}
    settings=k2040::LoadSettings();
    assert(settings.openMenuHotkey=="Ctrl+M"&&settings.scale>1.19&&settings.scale<1.21);
    assert(settings.positionX>.29&&settings.positionX<.31&&settings.hideBracketedText);
    assert(settings.closeAfterApply&&settings.menuSource=="GeneratedOnly"&&!settings.allowNoLooseModOptions);
#ifndef K2040_QAM_FUSION
    assert(settings.openMenuBuilderHotkey=="Ctrl+M"&&!settings.useGameUIColor);
    assert(settings.showControlHints&&settings.aeAutoReequipAfterApply);
#endif
    assert(read()==old);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / "ini.cpp"
            source.write_text(code)
            for variant in ("fusion", "prisma"):
                work = root / variant
                work.mkdir()
                cmd = [self.compiler(), "-std=c++20", "-Wall", "-Wextra", "-Werror",
                       "-I", str(ROOT / "include"), str(ROOT / "src/Settings.cpp"),
                       str(source), "-o", str(work / "test")]
                if variant == "fusion":
                    cmd.append("-DK2040_QAM_FUSION=1")
                subprocess.run(cmd, check=True, capture_output=True, text=True, timeout=40)
                subprocess.run([str(work / "test")], cwd=work, check=True, timeout=10)

    def test_active_preferences_and_legacy_roundtrip(self):
        # Compile the exact production general-settings functions in isolation.
        # Only the game-dependent save gate and surrounding weapon document
        # are stubbed. JSON parsing, serialization, validation and edits
        # come directly from the maintained UserSettings.cpp source.
        src = (ROOT / "src/UserSettings.cpp").read_text()
        def section(start, end):
            a = src.index(start)
            return src[a:src.index(end, a)]
        doc = section("    struct PreferencesDocument\n", "        std::vector<WeaponPreferences> weapons;") + "};\n"
        readers = section("    const JsonValue* FindMember(", "    bool IsSupportedSchemaVersion(")
        validators = section("    bool IsPresentationName(", "    std::uint32_t ParseLocalFormId(")
        load = section("            if (!general ||", "                ++g_diagnostics.malformedRecordCount;")
        # Use the same compound predicate and real parser; the surrounding
        # load-state diagnostics are not needed by this isolated fixture.
        load += "return false;\n}\nreturn true;\n}\n"
        write = section("            bool wroteValue = false;", '            json << "\\n  },\\n";')
        operations = section("    QuickMenuPreferences GetQuickMenuPreferences()", "    bool ResetGeneralPreferences()")
        prelude = r'''
#include "UserSettings.h"
#include "Settings.h"
#include "GameplayKeybindPolicy.h"
#include "JsonPreferencesParser.h"
#include "JsonEscape.h"
#include <algorithm>
#include <cassert>
#include <iomanip>
#include <sstream>
#include <type_traits>
using namespace k2040;
using namespace k2040::json;
'''
        harness = prelude + doc + """
PreferencesDocument g_document;
using k2040::JsonEscape;
void EnsureLoaded() {}
bool CanMutatePreferences() {return true;}
void MarkDirty() {}
namespace k2040 {
const Settings& GetSettings() {static Settings s;return s;}
}
""" + readers + validators + """
bool loadGeneral(const std::string& text) {
    g_document={};
    auto parsed=JsonParser(text).Parse();
    const auto* general=parsed?parsed->AsObject():nullptr;
""" + load + """
std::string saveGeneral() {
    std::ostringstream json;json<<"{";
""" + write + """
    json<<"}";return json.str();
}
namespace k2040 {
""" + operations + """
}
template<class T> concept LegacyOptions = requires(T t) {
    t.menuBuilderHotkey;t.theme;t.controlHints;t.allowMovementWhileOpen;
    t.menuSlowdown;t.builderPanelWidth;t.builderPanelHeight;
    t.settingsPanelWidth;t.settingsPanelHeight;
};
int main() {
    const std::string old=R"({"quickMenuHotkey":"Mouse4","menuBuilderHotkey":"Mouse4","theme":"custom","controlHints":"always","allowMovementWhileOpen":true,"menuSlowdown":0.4,"builderPanelWidth":0.7,"builderPanelHeight":0.8,"settingsPanelWidth":0.6,"settingsPanelHeight":0.9,"backgroundOpacity":0.65,"closeAfterApply":true,"cheatMode":false})";
#ifdef K2040_QAM_FUSION
    static_assert(!LegacyOptions<QuickMenuPreferences>);
    assert(loadGeneral(old));
    auto prefs=GetQuickMenuPreferences();
    assert(prefs.quickMenuHotkey=="Mouse4"&&prefs.closeAfterApply&&!prefs.cheatMode);
    assert(prefs.fusionBackgroundOpacity==.65);
    prefs.quickMenuHotkey="Ctrl+M";prefs.fusionBackgroundOpacity=.3;
    assert(SetQuickMenuPreferences(prefs));
    auto before=JsonParser(old).Parse();
    auto after=JsonParser(saveGeneral()).Parse();
    assert(before&&after);
    for(auto key:{"menuBuilderHotkey","theme","controlHints","allowMovementWhileOpen","menuSlowdown","builderPanelWidth","builderPanelHeight","settingsPanelWidth","settingsPanelHeight","backgroundOpacity"}) {
        const auto& a=before->AsObject()->at(key);
        const auto& b=after->AsObject()->at(key);
        if(auto v=a.AsString())assert(b.AsString()&&*v==*b.AsString());
        if(auto v=a.AsBool())assert(b.AsBool()&&*v==*b.AsBool());
        if(auto v=a.AsNumber())assert(b.AsNumber()&&*v==*b.AsNumber());
    }
    assert(loadGeneral(saveGeneral()));
    assert(GetQuickMenuPreferences().quickMenuHotkey=="Ctrl+M");
    assert(loadGeneral(R"({"quickMenuHotkey":"Mouse4","menuBuilderHotkey":"F03","theme":"obsolete","controlHints":"obsolete"})"));
    assert(loadGeneral("{}"));
    prefs=GetQuickMenuPreferences();prefs.quickMenuHotkey="Alt+K";
    assert(SetQuickMenuPreferences(prefs));
    auto fresh=JsonParser(saveGeneral()).Parse();
    for(auto key:{"menuBuilderHotkey","theme","controlHints","allowMovementWhileOpen","menuSlowdown","builderPanelWidth","builderPanelHeight","settingsPanelWidth","settingsPanelHeight","backgroundOpacity"})
        assert(!fresh->AsObject()->contains(key));
    assert(!loadGeneral(R"({"quickMenuHotkey":"F03"})"));
    assert(!loadGeneral(R"({"menuBuilderHotkey":true})")); // preserve malformed-file safeguard
#else
    static_assert(LegacyOptions<QuickMenuPreferences>);
    assert(!loadGeneral(old)); // real legacy renderer still checks duplicate active bindings
    assert(loadGeneral(R"({"quickMenuHotkey":"Shift+K","menuBuilderHotkey":"Ctrl+Shift+K","theme":"custom","allowMovementWhileOpen":true})"));
    auto prefs=GetQuickMenuPreferences();
    assert(prefs.theme=="custom"&&prefs.allowMovementWhileOpen);
    prefs.quickMenuHotkey=prefs.menuBuilderHotkey;
    assert(!SetQuickMenuPreferences(prefs));
#endif
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / "prefs.cpp"
            source.write_text(harness)
            for variant in ("fusion", "prisma"):
                target = root / variant
                cmd = [self.compiler(), "-std=c++20", "-Wall", "-Wextra", "-Werror",
                       "-I", str(ROOT / "include"), str(source), "-o", str(target)]
                if variant == "fusion":
                    cmd.append("-DK2040_QAM_FUSION=1")
                built = subprocess.run(cmd, capture_output=True, text=True, timeout=40)
                self.assertEqual(built.returncode, 0, built.stderr[-4000:])
                result = subprocess.run([str(target)], capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 0, result.stderr[-2000:])


if __name__ == "__main__":
    unittest.main()
