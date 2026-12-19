"""Runtime Database opt-in build contract; no real dependencies required."""
import hashlib
import importlib.util
import json
from pathlib import Path
import tempfile
import struct
import zipfile
import unittest
from unittest.mock import patch
import re

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("build_fusion_rd", ROOT / "scripts/build-fusion-rd.py")
BUILDER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILDER)
PACKAGE_SPEC = importlib.util.spec_from_file_location("package_fusion_rd", ROOT / "scripts/package-fusion-rd.py")
PACKAGE = importlib.util.module_from_spec(PACKAGE_SPEC)
PACKAGE_SPEC.loader.exec_module(PACKAGE)

class RuntimeDatabaseBuild(unittest.TestCase):
    def test_pinned_build_sources_match(self):
        pins = json.loads((BUILDER.ADAPTER / "qam-source-pins.json").read_text())
        self.assertIn("src/RuntimeState.cpp", pins)
        self.assertIn("fusion/FusionBuilder.cpp", pins)
        for name, digest in pins.items():
            self.assertEqual(BUILDER.digest(ROOT / name), digest, name)

    def test_dependency_tree_changes_detected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "file").write_bytes(b"first")
            count, original = BUILDER.tree_digest(root)
            self.assertEqual(count, 1)
            self.assertEqual(original, hashlib.sha256(
                b"file\0" + hashlib.sha256(b"first").digest()).hexdigest())
            (root / "file").write_bytes(b"changed")
            self.assertNotEqual(BUILDER.tree_digest(root), (count, original))

    def test_symlink_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "link").symlink_to(root / "missing")
            with self.assertRaises(ValueError):
                BUILDER.tree_digest(root)

    def test_bad_dependencies_leave_no_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "host.dll").write_bytes(b"fixture")
            (root / "deps").mkdir()
            with patch.object(BUILDER, "check_idle"):
                with self.assertRaisesRegex(ValueError, "real source directory"):
                    BUILDER.build(root / "deps", root, root / "host.dll", root / "output", 1)
            self.assertFalse((root / "output").exists())

    def test_root_symlink_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "real").mkdir()
            (root / "link").symlink_to(root / "real", target_is_directory=True)
            with self.assertRaises(ValueError):
                BUILDER.tree_digest(root / "link")

    def test_idle_probe_fails_closed(self):
        for status in (0, 2, 3):
            with patch.object(BUILDER.sp, "run") as run:
                run.return_value.returncode = status
                with self.assertRaises(RuntimeError):
                    BUILDER.check_idle()
        with patch.object(BUILDER.sp, "run") as run:
            run.return_value.returncode = 1
            BUILDER.check_idle()

    def test_invalid_pe_rejected_before_external_inspection(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "invalid.dll"
            for data in (b"", b"MZ", b"MZ" + bytes(58) + b"\xff"*4):
                p.write_bytes(data)
                with patch.object(BUILDER.sp, "check_output") as inspect:
                    with self.assertRaises(ValueError):
                        BUILDER.validate_dll(p)
                    inspect.assert_not_called()

    def test_og_metadata_and_exact_imports(self):
        # A tiny PE-shaped fixture and synthetic llvm-readobj output
        # isolate the validator. It is never executed or shipped.
        pe = bytearray(4096)
        pe[:2] = b"MZ"
        struct.pack_into("<I", pe, 60, 64)
        pe[64:68] = b"PE\0\0"
        struct.pack_into("<HHIIIHH", pe, 68, 0x8664, 2, 0, 0, 0, 240, 0x2000)
        struct.pack_into("<H", pe, 88, 0x20b)
        struct.pack_into("<II", pe, 144, 0x4000, 512)
        struct.pack_into("<I", pe, 196, 16)
        struct.pack_into("<II", pe, 200, 0x3000, 0x100)
        struct.pack_into("<8sIIIIIIHHI", pe, 328, b".text", 0x200, 0x1000, 0x200, 512, 0, 0, 0, 0, 0x60000020)
        struct.pack_into("<8sIIIIIIHHI", pe, 368, b".data", 0x1000, 0x2000, 0x1000-1024, 1024, 0, 0, 0, 0, 0xc0000040)
        # Export directory occupies the end of the backed data section.
        struct.pack_into("<II", pe, 200, 0x2a00, 0x100)
        struct.pack_into("<I", pe, 1024, 1)
        struct.pack_into("<I", pe, 1024+0x210, (1<<24)|(10<<16)|(163<<4))
        exports = "\n".join(f"Export {{\n  Name: F4SEPlugin_{name}\n  RVA: {rva:#x}\n}}" for name,rva in
            (("Load",0x1000),("Query",0x1008),("Version",0x2000)))
        names = [f"symbol_{i}" for i in range(BUILDER.FUSION_IMPORT_COUNT)]
        def listing(symbols):
            return exports + "\nDelayImport {\n  Name: FusionFramework.dll\n" + "".join(
                f"  Import {{\n    Symbol: {name} (0)\n  }}\n" for name in symbols) + "}\n"
        expected = hashlib.sha256("\n".join(sorted(names)).encode()).hexdigest()
        with tempfile.TemporaryDirectory() as tmp:
            dll = Path(tmp) / "fixture.dll"
            dll.write_bytes(pe)
            with patch.object(BUILDER, "FUSION_IMPORTS_SHA256", expected), patch.object(BUILDER.sp, "check_output") as inspect:
                inspect.return_value = listing(names)
                self.assertEqual(BUILDER.validate_dll(dll), inspect.return_value)
                inspect.return_value = listing(names[:-1] + ["unexpected"])
                with self.assertRaisesRegex(ValueError, "import inventory"):
                    BUILDER.validate_dll(dll)
                inspect.return_value = listing(names) + "\nImport {\n  Name: fusionframework.DLL\n}\n"
                with self.assertRaisesRegex(ValueError, "eagerly imported"):
                    BUILDER.validate_dll(dll)
                for bad,reason in (
                    (exports.replace("RVA: 0x1000","RVA: 0x2000"),"Non-callable F4SE"),
                    (exports.replace("RVA: 0x2000","RVA: 0x1000"),"metadata location"),
                    (exports.replace("RVA: 0x1008","RVA: 0x2a00"),"Non-callable F4SE"),
                    (exports + "\n" + exports,"Duplicate Fusion export")):
                    inspect.return_value = listing(names).replace(exports,bad,1)
                    with self.assertRaisesRegex(ValueError,reason):
                        BUILDER.validate_dll(dll)
                inspect.return_value = listing(names)
                struct.pack_into("<I", pe, 1024+0x214, (1<<24)|(11<<16)|(240<<4))
                dll.write_bytes(pe)
                with self.assertRaisesRegex(ValueError, "audited OG runtime"):
                    BUILDER.validate_dll(dll)
                # The explicit owner-QA build follows RD's signature and
                # AE structure-family metadata, never NoStructs or an
                # exact modern patch whitelist. A normal build cannot
                # accidentally be packaged as AE-capable.
                struct.pack_into("<I", pe, 1024+0x214, 0)
                struct.pack_into("<II", pe, 1024+0x208, 1, 6)
                dll.write_bytes(pe)
                self.assertEqual(BUILDER.validate_dll(dll, owner_modern_qa=True), inspect.return_value)
                with self.assertRaisesRegex(ValueError, "explicit modern owner QA"):
                    BUILDER.validate_dll(dll)
                for address_flags,struct_flags in ((0,0),(1,1),(1,2),(4,4),(1,4),(1,7)):
                    struct.pack_into("<II", pe, 1024+0x208, address_flags, struct_flags)
                    dll.write_bytes(pe)
                    with self.assertRaisesRegex(ValueError, "explicit modern owner QA"):
                        BUILDER.validate_dll(dll, owner_modern_qa=True)

    def test_sdk_receipt_rejects_changed_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            sdk=Path(tmp)
            files={name:b"fixture"+name.encode() for name in
                ("header.h","FusionFramework.def","FusionFramework.lib")}
            for name,data in files.items(): (sdk/name).write_bytes(data)
            hashes={name:BUILDER.digest(sdk/name) for name in files}
            pins={"header.h":hashes["header.h"]}
            receipt={"host_sha256":"host","required_only":True,
                "library_exports":BUILDER.FUSION_IMPORT_COUNT,"files":hashes.copy()}
            path=sdk/"sdk-receipt.json"
            with patch.object(BUILDER.SDK,"sdk_pins",return_value=pins):
                path.write_text(json.dumps(receipt))
                self.assertEqual(BUILDER.verify_sdk_receipt(sdk,"host"),BUILDER.digest(path))
                with self.assertRaisesRegex(ValueError,"host/import"):
                    BUILDER.verify_sdk_receipt(sdk,"different")
                f=sdk/"FusionFramework.lib"
                f.write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError,"input changed"):
                    BUILDER.verify_sdk_receipt(sdk,"host")
                f.write_bytes(files[f.name])
                (sdk/"extra").write_bytes(b"unexpected")
                with self.assertRaisesRegex(ValueError,"inventory changed"):
                    BUILDER.verify_sdk_receipt(sdk,"host")
                (sdk/"extra").unlink()
                # A changed header plus a rewritten receipt is not a new pin.
                (sdk/"header.h").write_bytes(b"modified")
                receipt["files"]["header.h"]=BUILDER.digest(sdk/"header.h")
                path.write_text(json.dumps(receipt))
                with self.assertRaisesRegex(ValueError,"independently pinned"):
                    BUILDER.verify_sdk_receipt(sdk,"host")

    def test_stale_recipe_cannot_package(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            (p / "build-receipt.json").write_text(json.dumps({"recipe_sha256": "stale"}))
            with self.assertRaisesRegex(ValueError, "different source recipe"):
                PACKAGE.package(p, p, p / "test.zip")
            self.assertFalse((p / "test.zip").exists())

    def test_archive_atomic_no_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            z = p / "test.zip"
            with patch.object(PACKAGE.zipfile.ZipFile, "testzip", return_value="bad"):
                with self.assertRaises(ValueError):
                    PACKAGE.write_verified_archive({"file": b"payload"}, z)
            self.assertEqual(list(p.iterdir()), [])
            PACKAGE.write_verified_archive({"file": b"payload"}, z)
            original = z.read_bytes()
            with zipfile.ZipFile(z) as archive:
                self.assertEqual(archive.read("file"), b"payload")
            with self.assertRaises(FileExistsError):
                PACKAGE.write_verified_archive({"file": b"other"}, z)
            self.assertEqual(z.read_bytes(), original)
            self.assertEqual(list(p.iterdir()), [z])

    def test_guard_pins_exact_og_mappings(self):
        text = (BUILDER.ADAPTER / "RDCapabilities.h").read_text()
        records = re.findall(r"^\s*\{\s*(\d+),\s*(\d+),\s*(0x[0-9A-F]+),\s*Access::\w+,\s*-?\d+\s*\}", text, re.M)
        self.assertEqual(len(records), 32)
        self.assertEqual(len({a for a, _, _ in records}), 32)
        self.assertEqual({a:(b,c) for a,b,c in records}["1153963"], ("0", "0x1403730"))
        self.assertEqual(sum(b!="0" for _,b,_ in records),31)
        patch=(BUILDER.ADAPTER/"rd-startup-gate.patch").read_text()
        self.assertIn("FirstInvalid(Family::og",patch)
        self.assertIn("if (!Eligible(version))",patch)
        loader=(BUILDER.ADAPTER/"qam-startup.patch").read_text()
        self.assertIn("CheckMappedCapabilities()",loader)
        self.assertEqual(loader.count("!k2040::rd_runtime::Eligible(f4se->RuntimeVersion())"),2)

if __name__ == "__main__":
    unittest.main()
