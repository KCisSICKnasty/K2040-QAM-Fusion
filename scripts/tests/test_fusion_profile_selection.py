"""Exercise the production profile scanner/import selector with a disposable catalog."""
from pathlib import Path
import subprocess
import shutil
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class FusionProfileSelection(unittest.TestCase):
    def test_scanner_and_import_use_one_consistent_catalog(self):
        compiler = shutil.which("g++") or shutil.which("clang++")
        self.assertIsNotNone(compiler, "Native C++ compiler required")
        source = (ROOT / "src/UserSettings.cpp").read_text()
        start = source.index("    struct WeaponMenuProfileScan")
        scanner = source[start:source.index("    std::string SanitizeFileComponent", start)]
        start = source.index("#ifdef K2040_QAM_FUSION\n    WeaponMenuProfileResult ImportWeaponMenuProfile(")
        end = source.index("        auto* existing = FindWeapon(menu.weapon);", start)
        # Keep the actual scanner and all import admission/selection checks.
        # Only replace the subsequent persistence transaction with recording
        # which parsed profile would enter it. No game code or saves involved.
        selector = source[start:end] + """
        result.success = true;
        result.fileName = imported.path.filename().string();
        return result;
    }
"""
        harness = r'''
#include "UserSettings.h"
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iterator>
#include <optional>
#include <string_view>
#include <vector>
namespace fs=std::filesystem;
using namespace k2040;
namespace k2040 {
    fs::path GetWeaponMenuProfileDirectory(){return "WeaponMenus";}
    fs::path GetWeaponMenuExportDirectory(){return "Exports";}
    namespace log {void Warn(const std::string&) {}}
}
struct Identity {
    std::string key,plugin="Test.esm";
    unsigned localFormId=100;
    bool IsUsable() const {return !key.empty();}
};
Identity ToPersisted(const FormRef& weapon){return {weapon.persistentKey};}
struct ParsedWeaponMenuProfile {
    fs::path path;
    std::string profileName;
    struct {Identity weapon;} weapon;
};
constexpr unsigned kMaximumWeaponMenuProfileFiles=256;
bool HasWeaponMenuProfileExtension(const fs::path& path){return path.extension()==".json";}
static unsigned parsedCount=0;
std::optional<ParsedWeaponMenuProfile> ParseWeaponMenuProfile(const fs::path& path,std::string& error) {
    ++parsedCount;
    std::ifstream in(path);std::string key;in>>key;
    if(!in||key=="invalid"){error="invalid";return std::nullopt;}
    return ParsedWeaponMenuProfile{path,path.stem().string(),{{key}}};
}
void EnsureLoaded(){}
bool CanMutatePreferences(){return true;}
''' + scanner + "\nnamespace k2040 {\n" + selector + r'''
}
static void put(const fs::path& file,const char* key="weapon") {
    std::ofstream out(file);out<<key;
}
int main() {
    fs::create_directory("WeaponMenus");
    fs::create_directory("Exports");
    put("WeaponMenus/b.json");put("WeaponMenus/c.json");
    put("Exports/b.json");put("Exports/other.json","other");
    put("Exports/bad.json","invalid");
    EcoWeaponMenu menu;menu.valid=true;menu.weapon.persistentIdentityValid=true;
    menu.weapon.persistentKey="weapon";menu.weapon.formId=100;
    auto list=ScanWeaponMenuProfiles(menu.weapon,false);
    assert(list.matchingProfiles.empty());
    assert(list.catalog.profiles.size()==3);
    assert(list.catalog.invalidFileCount==1&&list.catalog.otherWeaponCount==1);
    auto full=ScanWeaponMenuProfiles(menu.weapon,true);
    assert(full.matchingProfiles.size()==3);
    for(size_t i=0;i<3;++i) {
        const auto& row=list.catalog.profiles[i];
        assert(row.index==i&&row.fileName==full.catalog.profiles[i].fileName);
        assert(full.matchingProfiles[i].path.filename()==fs::path(row.fileName).filename());
    }
    // The catalog changes after the user has seen it. A new item shifts
    // every following index; the filename must still identify the choice.
    put("WeaponMenus/a.json");
    auto prior=parsedCount;
#ifdef K2040_QAM_FUSION
    auto result=ImportWeaponMenuProfile(menu,"WeaponMenus/c.json");
    assert(result.success&&result.fileName=="c.json"&&parsedCount-prior==6);
    fs::remove("WeaponMenus/c.json");
    auto missing=ImportWeaponMenuProfile(menu,"WeaponMenus/c.json");
    assert(!missing.success);
    assert(!ImportWeaponMenuProfile(menu,"c.json").success);
    assert(!ImportWeaponMenuProfile(menu,"../Exports/b.json").success);
    assert(ImportWeaponMenuProfile(menu,"Exports/b.json").success);
    assert(ImportWeaponMenuProfile(menu,"WeaponMenus/b.json").success);
    assert(!ImportWeaponMenuProfile(menu,"Exports/other.json").success);
#else
    auto result=ImportWeaponMenuProfile(menu,size_t{0});
    assert(result.success&&result.fileName=="b.json"&&parsedCount-prior==6);
    assert(!ImportWeaponMenuProfile(menu,size_t{99}).success);
#endif
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            fixture = directory / "fixture.cpp"
            fixture.write_text(harness)
            for mode in ("fusion", "prisma"):
                work = directory / mode
                work.mkdir()
                flags = ["-DK2040_QAM_FUSION=1"] if mode == "fusion" else []
                cmd = [compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                       *flags, "-I", str(ROOT / "include"), str(fixture), "-o", str(work / "test")]
                built = subprocess.run(cmd, capture_output=True, text=True, timeout=40)
                self.assertEqual(built.returncode, 0, built.stderr)
                result = subprocess.run([str(work / "test")], cwd=work, capture_output=True, text=True, timeout=10)
                self.assertEqual(result.returncode, 0, result.stderr)
