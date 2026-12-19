#!/usr/bin/env python3
"""Package Fusion QAM (OG-only or explicit OG + NG/AE owner QA) without deploying."""
from pathlib import Path
import argparse
import hashlib
import importlib.util
import json
import os
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("build_fusion_rd", ROOT / "scripts/build-fusion-rd.py")
BUILDER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILDER)
DLL = "F4SE/Plugins/K2040_Quick_Attach_Menu.dll"
README = """K2040 Fusion Quick Attach Menu 0.5.228

This package targets Fallout 4 1.10.163 (Old Gen) with matching F4SE.
It also needs Fusion Framework 2.2.0 and a compatible Runtime Database.
Those dependencies are not included.

Install this archive as a separate mod. Disable any other Quick Attach Menu
plugin first. In Fusion MOD SETTINGS, open Quick Attach Menu for Settings and
the separate Menu Builder entry. The default shortcut is Mouse 4.

Back up saves before use. If QAM warns that an operation is uncertain, stop
using the menu and do not save until you have checked the game state.
"""

README_RELEASE = """K2040 Fusion Quick Attach Menu 0.5.228
EXPERIMENTAL AE SUPPORT

Runtime status:
- Fallout 4 OG 1.10.163 is the established baseline.
- Fallout 4 AE 1.11.240 was owner-tested and reported working. AE support
  remains experimental and is not a broad compatibility guarantee.
- NG 1.10.980+ and other AE 1.11.137+ runtimes are experimental and unverified.

Requirements: matching Fallout 4 and F4SE, Fusion Framework 2.2.0, and a
Runtime Database installation with its valid f4rd-runtime.bin. This archive
contains only the QAM plugin and notices; it does not bundle those components.

Install the archive as a separate mod. Enable only one QAM DLL at a time;
disable older Prisma or Fusion QAM DLLs. In Fusion MOD SETTINGS, open Quick
Attach Menu for Settings and Menu Builder. The default shortcut is Mouse 4.

After applying an attachment, switch to another weapon and back if the model
does not update. This manual refresh is intentional; QAM does not script an
unequip/re-equip cycle on modern runtimes.

Back up saves before use. If QAM reports a warning or an operation leaves the
result uncertain, stop using the menu and do not save until you have checked
the game state. Runtime coverage beyond the explicitly tested AE build remains
experimental. Build and automated tests do not replace in-game testing.
"""


def write_verified_archive(files, output):
    # Verify a temporary archive before publishing the local file name.
    # A same-filesystem exclusive hard link cannot overwrite an existing ZIP.
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        staged = Path(tmp) / "candidate.zip"
        with zipfile.ZipFile(staged, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for name, content in sorted(files.items()):
                item = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
                item.compress_type = zipfile.ZIP_DEFLATED
                item.external_attr = 0o100644 << 16
                z.writestr(item, content, compresslevel=9)
        with zipfile.ZipFile(staged) as z:
            if z.testzip() is not None or len(z.namelist()) != len(files) or set(z.namelist()) != set(files):
                raise ValueError("Invalid archive")
            if any(z.read(name) != content for name, content in files.items()):
                raise ValueError("Archive content mismatch")
        os.link(staged, output)


def package(build, deps, output, *, release=False):
    if output.exists() or output.is_relative_to(ROOT):
        raise ValueError("Choose a new ZIP outside tracked source")
    receipt = json.loads((build / "build-receipt.json").read_text())
    if receipt.get("recipe_sha256") != BUILDER.recipe_digest():
        raise ValueError("Build receipt belongs to a different source recipe")
    pins = BUILDER.verify_inputs(deps)
    if (receipt.get("source_version") != BUILDER.VERSION or
        receipt.get("rd_revision") != pins["rd_revision"] or
        receipt.get("fresh_objects") is not True):
        raise ValueError("Build receipt does not match the pinned RD build")
    if BUILDER.verify_sdk_receipt(build / "sdk", receipt.get("fusion_host_sha256")) != receipt.get("fusion_sdk_receipt_sha256"):
        raise ValueError("Build receipt and Fusion SDK do not match")
    dll = build / "K2040_Quick_Attach_Menu.dll"
    binary = dll.read_bytes()
    if receipt["dll_sha256"] != hashlib.sha256(binary).hexdigest():
        raise ValueError("Build receipt and DLL do not match")
    owner_modern_qa = receipt.get("owner_modern_qa", False)
    if not isinstance(owner_modern_qa, bool):
        raise ValueError("Invalid owner QA build mode")
    if release and not owner_modern_qa:
        raise ValueError("Experimental AE release packaging requires the owner-modern QA build")
    BUILDER.validate_dll(dll, owner_modern_qa=owner_modern_qa)
    notices = [(ROOT / "THIRD_PARTY_NOTICES.md").read_text(),
               "Quick Attach Menu license\n" + (ROOT / "LICENSE").read_text()]
    for dep in pins["dependencies"]:
        source = deps / dep["name"]
        names = dep.get("license_files")
        if names is None:
            if dep["license"] == "MIT" and (source / "LICENSE").is_file():
                names = ["LICENSE"]
            elif dep["license"] == "BSL-1.0":
                # These Boost source archives carry BSL notices in headers
                # but omit the common license file; supply the same text.
                source = deps / "boost-stl-interfaces"
                names = ["LICENSE_1_0.txt"]
            else:
                raise ValueError("Missing license text for " + dep["name"])
        for name in names:
            notices.append(dep["repo"] + " (" + dep["ref"] + ")\n" +
                           (source / name).read_text(errors="strict"))
    for name in ("Fusion-LICENSE", "Fusion-THIRD_PARTY.md", "imgui/LICENSE.txt"):
        notices.append(name + "\n" + (build / "sdk" / name).read_text())
    readme = README_RELEASE if owner_modern_qa else README
    files = {DLL: binary, "README.txt": readme.encode(),
             "LICENSES.txt": ("\n\n" + ("\n\n" + "-" * 70 + "\n\n").join(notices)).encode()}
    write_verified_archive(files, output)
    print("Validated package SHA256:", BUILDER.digest(output))

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("build", "dependencies", "output"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument("--release", action="store_true",
                   help="Package an experimental-AE release archive from an owner-modern QA build")
    a = p.parse_args()
    package(a.build.resolve(), a.dependencies.resolve(), a.output.resolve(), release=a.release)
