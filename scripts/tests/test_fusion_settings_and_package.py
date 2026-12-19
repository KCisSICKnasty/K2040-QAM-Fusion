"""Fusion settings registration and exact owner-only archive, without legacy staging."""
from pathlib import Path
import importlib.util
import hashlib
import json
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("fusion_packager", ROOT / "scripts/package-fusion-rd.py")
PACKAGE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PACKAGE)
BUILDER = PACKAGE.BUILDER


class FusionSettingsAndPackage(unittest.TestCase):
    def test_owner_qa_package_uses_clean_public_instructions(self):
        build = (ROOT / "scripts/build-fusion-rd.py").read_text()
        bridge = (ROOT / "fusion/FusionQamBridge.cpp").read_text()
        self.assertIn("--owner-modern-qa", build)
        self.assertIn("-fusion-experimental", build)
        self.assertIn("0.5.228-fusion-experimental", bridge)
        self.assertIn("EXPERIMENTAL AE SUPPORT", PACKAGE.README_RELEASE)
        self.assertIn("AE 1.11.240", PACKAGE.README_RELEASE)
        self.assertNotIn("Preflight.log", PACKAGE.README_RELEASE)

    def test_owner_qa_keeps_modern_weapon_refresh_manual(self):
        build = (ROOT / "scripts/build-fusion-rd.py").read_text()
        bridge = (ROOT / "fusion/FusionQamBridge.cpp").read_text()
        self.assertNotIn("qam-guarded-refresh.patch", build)
        self.assertNotIn("qam-GuardedRefreshNative", build)
        self.assertIn("-DK2040_QAM_MODERN_OWNER_QA=1", build)
        self.assertIn('"GuardedRefreshCapabilities.h"', build)
        self.assertIn("switch to another weapon and back", bridge)
        self.assertIn("switch to another weapon and back", PACKAGE.README_RELEASE)

    def test_native_settings_and_builder_are_separate(self):
        bridge = (ROOT / "fusion/FusionQamBridge.cpp").read_text()
        registration = bridge.split("bool FusionQamBridge::Initialize()", 1)[1]
        self.assertIn('settings.settingsCategory = "Quick Attach Menu";', registration)
        self.assertIn('settings.settingsLabel = "Settings";', registration)
        self.assertIn('settings.settingsLabel = "Menu Builder";', registration)
        self.assertIn('fusionui::Register(settings_, settings)', registration)
        self.assertIn('fusionui::Register(builderSettings_, settings)', registration)
        for old in ("K2040_Unified_Settings.dll", "K2040_RequestModuleSettingsV1", "PrismaUI_F4"):
            self.assertNotIn(old, bridge)

    def test_old_renderer_and_settings_adapters_are_not_compiled(self):
        legacy = {"PrismaBridge.cpp", "SettingsHubAdapter.cpp", "SettingsHubAdapterV2.cpp",
                  "main.cpp", "Hotkey.cpp", "InputHandler.cpp"}
        self.assertTrue(legacy <= BUILDER.LEGACY_EXCLUDED)
        xmake = (ROOT / "xmake.lua").read_text()
        block = xmake.split('add_files("src/**.cpp")', 1)[1].split('add_files("fusion/*.cpp")', 1)[0]
        for name in legacy:
            self.assertIn('"src/' + name + '"', block)

    def test_native_binding_defaults_and_reservation(self):
        defaults = (ROOT / "include/GameplayShortcutDefaults.h").read_text()
        fusion = defaults.split("#ifdef K2040_QAM_FUSION", 1)[1].split("#else", 1)[0]
        self.assertIn('kQuickDefault[] = "Mouse4"', fusion)
        self.assertIn('kBuilderDefault[] = "Unbound"', fusion)
        bridge = (ROOT / "fusion/FusionQamBridge.cpp").read_text()
        self.assertIn('SaveBinding(pad ? "None" : gameplay_keys::kQuickDefault', bridge)

    def test_fusion_archive_excludes_all_legacy_payloads(self):
        # Exercise the actual packager with synthetic build-gate fixtures,
        # not a shipped DLL or a substitute for the real binary acceptance.
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            build = root / "build"
            sdk = build / "sdk"
            sdk.mkdir(parents=True)
            (sdk / "imgui").mkdir()
            for name in ("Fusion-LICENSE", "Fusion-THIRD_PARTY.md", "imgui/LICENSE.txt"):
                (sdk / name).write_text("Fixture notice")
            payload = b"synthetic DLL fixture; never install"
            (build / "K2040_Quick_Attach_Menu.dll").write_bytes(payload)
            for name in ("Data/MCM/Config/legacy.json",
                         "Data/F4SE/Plugins/K2040_Unified_Settings.dll",
                         "Data/PrismaUI_F4/views/legacy.html"):
                f = build / name
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_text("Legacy payload must not be copied")
            receipt = {"recipe_sha256": BUILDER.recipe_digest(),
                       "source_version": BUILDER.VERSION, "rd_revision": "fixture",
                       "fresh_objects": True, "fusion_host_sha256": "fixture",
                       "fusion_sdk_receipt_sha256": "fixture",
                       "dll_sha256": hashlib.sha256(payload).hexdigest()}
            (build / "build-receipt.json").write_text(json.dumps(receipt))
            with patch.object(BUILDER, "verify_inputs", return_value={"rd_revision": "fixture", "dependencies": []}), \
                 patch.object(BUILDER, "verify_sdk_receipt", return_value="fixture"), \
                 patch.object(BUILDER, "validate_dll") as validate:
                first, second = root / "first.zip", root / "second.zip"
                PACKAGE.package(build, root, first)
                PACKAGE.package(build, root, second)
                self.assertEqual(validate.call_count, 2)
                self.assertEqual(first.read_bytes(), second.read_bytes())
                with zipfile.ZipFile(first) as z:
                    self.assertIsNone(z.testzip())
                    self.assertEqual(sorted(z.namelist()), sorted([PACKAGE.DLL, "README.txt", "LICENSES.txt"]))
                    self.assertEqual(z.read(PACKAGE.DLL), payload)
                    instructions = z.read("README.txt").decode()
                    self.assertIn("Fusion MOD SETTINGS", instructions)
                    self.assertIn("separate Menu Builder entry", instructions)
                # The exact same package layout is used for explicit owner QA;
                # the receipt changes the metadata gate and test instructions.
                receipt["owner_modern_qa"] = True
                (build / "build-receipt.json").write_text(json.dumps(receipt))
                qa = root / "qa.zip"
                PACKAGE.package(build, root, qa)
                validate.assert_called_with(build / "K2040_Quick_Attach_Menu.dll", owner_modern_qa=True)
                with zipfile.ZipFile(qa) as z:
                    self.assertIsNone(z.testzip())
                    self.assertEqual(sorted(z.namelist()), sorted([PACKAGE.DLL, "README.txt", "LICENSES.txt"]))
                    self.assertEqual(z.read(PACKAGE.DLL), payload)
                    instructions = z.read("README.txt").decode()
                    self.assertIn("AE 1.11.240", instructions)
                    self.assertIn("other AE 1.11.137+ runtimes are experimental", instructions)
                    self.assertIn("switch to another weapon and back", instructions)
                    self.assertIn("Back up saves before use", instructions)
                release = root / "release.zip"
                PACKAGE.package(build, root, release, release=True)
                with zipfile.ZipFile(release) as z:
                    self.assertIsNone(z.testzip())
                    self.assertEqual(sorted(z.namelist()), sorted([PACKAGE.DLL, "README.txt", "LICENSES.txt"]))
                    instructions = z.read("README.txt").decode()
                    self.assertIn("EXPERIMENTAL", instructions)
                    self.assertIn("AE 1.11.240", instructions)
                    self.assertIn("switch to another weapon and back", instructions)
