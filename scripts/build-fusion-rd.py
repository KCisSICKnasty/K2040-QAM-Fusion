#!/usr/bin/env python3
"""Fusion QAM Runtime Database cross-build; optional OG + NG/AE owner QA; never deploys.

Uses pinned, independently obtained source trees. Creates only a new
private output directory. Original QAM and SDK sources remain untouched.
"""
from pathlib import Path
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import importlib.util
import json
import re
import struct
import shutil
import subprocess as sp
import sys

MODULE = Path(__file__).resolve().parents[1]
ADAPTER = MODULE / "scripts/rd"
SDK_SPEC = importlib.util.spec_from_file_location("qam_fusion_sdk", MODULE / "scripts/prepare-fusion-sdk.py")
SDK = importlib.util.module_from_spec(SDK_SPEC)
SDK_SPEC.loader.exec_module(SDK)
VERSION = "0.5.228"
MSVC_VERSION = "14.44.35207"
WINSDK_VERSION = "10.0.26100.0"
# QA28 import set plus three compiled Builder literal-label imports.
# The complete clean link must still match this exact inventory.
FUSION_IMPORT_COUNT = 117
FUSION_IMPORTS_SHA256 = "48c97ec6dd865657ae8aaf0713991600765c1cd917d84e8bbb2e3cb080274417"
DEPENDENCIES = ("rsm-mmio", "boost-stl-interfaces", "fmt", "spdlog",
                "boost-assert", "zycore", "boost-type-traits", "boost-config", "zydis")
LEGACY_EXCLUDED = {"PrismaBridge.cpp", "SettingsHubAdapter.cpp",
                   "SettingsHubAdapterV2.cpp", "main.cpp", "Hotkey.cpp",
                   "InputHandler.cpp"}

def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def tree_digest(root):
    if root.is_symlink() or not root.is_dir():
        raise ValueError(f"Expected a real source directory: {root}")
    h = hashlib.sha256()
    count = 0
    for f in sorted(root.rglob("*")):
        if f.is_symlink():
            raise ValueError(f"Unexpected dependency symlink: {f}")
        if f.is_file():
            h.update(f.relative_to(root).as_posix().encode() + b"\0" +
                     bytes.fromhex(digest(f)))
            count += 1
        elif not f.is_dir():
            raise ValueError(f"Unsupported dependency entry: {f}")
    return count, h.hexdigest()

def verify_inputs(deps):
    names = re.findall(r'^\s*"([^"]+)",$', (MODULE / "fusion/FusionHostImports.h").read_text(), re.M)
    if (len(names) != FUSION_IMPORT_COUNT or len(set(names)) != len(names) or
        hashlib.sha256("\n".join(sorted(names)).encode()).hexdigest() != FUSION_IMPORTS_SHA256):
        raise ValueError("Required host export inventory does not match the audited link")
    pins = json.loads((ADAPTER / "dependency-pins.json").read_text())
    for item in pins["dependencies"]:
        actual = tree_digest(deps / item["name"])
        if actual != (item["files"], item["tree_sha256"]):
            raise ValueError(f"Dependency does not match pinned tree: {item['name']}")
    expected = json.loads((ADAPTER / "qam-source-pins.json").read_text())
    present = set()
    for part in ("src", "fusion", "include"):
        root = MODULE / part
        if root.is_symlink():
            raise ValueError(f"Unexpected QAM source symlink: {part}")
        for f in root.rglob("*"):
            if f.is_symlink():
                raise ValueError(f"Unexpected QAM source symlink: {f}")
            if f.is_file() and f.suffix in (".cpp", ".h"):
                present.add(f.relative_to(MODULE).as_posix())
    if present != set(expected):
        raise ValueError("QAM input inventory changed; review the adaptation")
    for name, sha in expected.items():
        if digest(MODULE / name) != sha:
            raise ValueError(f"QAM input changed; review the adaptation: {name}")
    return pins

def check_idle():
    status = sp.run(["pgrep", "-x", "Fallout4.exe"], stdout=sp.DEVNULL).returncode
    if status == 0:
        raise RuntimeError("Fallout 4 is active; defer the cross-build")
    if status != 1:
        raise RuntimeError("Could not verify that Fallout 4 is idle")

def recipe_digest():
    # Bind package validation to the exact pinned source and patch recipe.
    files = [Path(__file__), MODULE / "scripts/prepare-fusion-sdk.py"]
    files.extend(f for f in ADAPTER.iterdir() if f.is_file())
    h = hashlib.sha256()
    for f in sorted(files):
        h.update(f.relative_to(MODULE).as_posix().encode() + b"\0" +
                 bytes.fromhex(digest(f)))
    return h.hexdigest()

def validate_dll(dll, *, owner_modern_qa=False):
    data = dll.read_bytes()
    image = SDK.HostImage(data)
    info = sp.check_output(["llvm-readobj", "--coff-exports", "--coff-imports", str(dll)], text=True)
    if digest(dll) != hashlib.sha256(data).hexdigest():
        raise ValueError("QAM DLL changed during inspection")
    exports = SDK.export_addresses(re.findall(r"Name: (\S+)\s+RVA: (0x[0-9A-Fa-f]+)", info))
    if set(exports) != {"F4SEPlugin_Load", "F4SEPlugin_Query", "F4SEPlugin_Version"}:
        raise ValueError("Unexpected F4SE exports")
    for name in ("F4SEPlugin_Load", "F4SEPlugin_Query"):
        if image.file_offset(exports[name], 1, executable=True) is None:
            raise ValueError("Non-callable F4SE export: " + name)
    # PluginVersionData must be file-backed data, not a forwarder or code.
    rva = exports["F4SEPlugin_Version"]
    begin = image.file_offset(rva, 0x45C)
    if (begin is None or rva < image.export_range[1] and rva+0x45C > image.export_range[0]
            or image.file_offset(rva, 1, executable=True) is not None):
        raise ValueError("Invalid F4SE version metadata location")
    meta = data[begin:begin+0x45C]
    og = (1 << 24) | (10 << 16) | (163 << 4)
    # Match the exact build-mode metadata. The owner-QA path follows
    # CommonLibF4RD's signature resolver and NG/AE layout-family declarations,
    # never the NoStructs flag or a promise of in-game compatibility.
    independence = (1, 6) if owner_modern_qa else (0, 0)
    if (len(meta) != 0x45C or struct.unpack_from("<I", meta)[0] != 1 or
        struct.unpack_from("<II", meta, 0x208) != independence or
        struct.unpack_from("<16I", meta, 0x210) != (og,) + (0,)*15):
        raise ValueError("Plugin metadata does not match the audited OG runtime / explicit modern owner QA contract")
    eager = re.findall(r"^Import \{\s+Name: (\S+)", info, re.M)
    if any(name.lower() == "fusionframework.dll" for name in eager):
        raise ValueError("Fusion must not be eagerly imported")
    if info.count("DelayImport {") != 1:
        raise ValueError("Expected exactly one delayed Fusion import block")
    delayed = info.split("DelayImport {", 1)[1].split("\n}", 1)[0]
    imports = re.findall(r"Symbol: (\S+) \(\d+\)", delayed)
    if ("Name: FusionFramework.dll" not in delayed or len(imports) != FUSION_IMPORT_COUNT or
        hashlib.sha256("\n".join(sorted(imports)).encode()).hexdigest() != FUSION_IMPORTS_SHA256):
        raise ValueError("Unexpected Fusion import inventory")
    return info

def run(args, log, cwd):
    with log.open("w") as out:
        r = sp.run([str(x) for x in args], cwd=cwd, stdout=out, stderr=sp.STDOUT)
    if r.returncode:
        raise RuntimeError(f"{log.name}: exit {r.returncode}\n" +
                           log.read_text(errors="replace")[-3500:])

def patch(root, name, out):
    run(["patch", "--batch", "--forward", "--fuzz=0", "-p1",
         "-d", root, "-i", ADAPTER / name], out / (name + ".log"), out)

def verify_sdk_receipt(sdk, host_sha):
    receipt = json.loads((sdk / "sdk-receipt.json").read_text())
    if (receipt.get("host_sha256") != host_sha or
        receipt.get("required_only") is not True or
        receipt.get("library_exports") != FUSION_IMPORT_COUNT):
        raise ValueError("Fusion SDK receipt does not match the host/import contract")
    expected = receipt.get("files")
    pins = SDK.sdk_pins()
    if not isinstance(expected, dict) or set(expected) != set(pins) | {"FusionFramework.def", "FusionFramework.lib"}:
        raise ValueError("Missing or unexpected Fusion SDK input inventory")
    if any(expected[name] != sha for name, sha in pins.items()):
        raise ValueError("Fusion SDK receipt differs from independently pinned inputs")
    present = {f.relative_to(sdk).as_posix() for f in sdk.rglob("*")
               if f.is_file() and f.name != "sdk-receipt.json"}
    if present != set(expected) or any(f.is_symlink() for f in sdk.rglob("*")):
        raise ValueError("Fusion SDK input inventory changed")
    for name, sha in expected.items():
        if digest(sdk / name) != sha:
            raise ValueError("Fusion SDK input changed: " + name)
    return digest(sdk / "sdk-receipt.json")


def build(deps, msvc, fusion, out, jobs, *, owner_modern_qa=False):
    check_idle()
    if out.exists() or out.is_relative_to(MODULE) or out.is_relative_to(deps):
        raise ValueError("Use a new private output directory outside module/dependencies")
    if any(not x.is_file() for x in (fusion, ADAPTER / "prelude.h")):
        raise ValueError("Required build input unavailable")
    pins = verify_inputs(deps)
    recipe = recipe_digest()
    host_sha = digest(fusion)
    # Fail before copying sources or fetching the Fusion SDK.
    vc = msvc / "VC/Tools/MSVC" / MSVC_VERSION
    kit = msvc / "Windows Kits/10"
    includes = [vc / "include"] + [
        kit / "Include" / WINSDK_VERSION / x for x in ("shared", "um", "ucrt", "winrt", "cppwinrt")]
    libpaths = [vc / "lib/x64"] + [
        kit / "Lib" / WINSDK_VERSION / x / "x64" for x in ("um", "ucrt")]
    if not all(x.is_dir() for x in includes + libpaths):
        raise ValueError("Pinned Windows SDK/toolset folders unavailable")
    out.mkdir(parents=True)
    source = out / "qam"
    sdkroot = out / "CommonLibF4RD"
    rd = sdkroot / "CommonLibF4"
    source.mkdir()
    for part in ("src", "fusion", "include"):
        shutil.copytree(MODULE / part, source / part)
    shutil.copytree(deps / "CommonLibF4RD", sdkroot)
    for name in ("qam-inventory.patch", "qam-fusion.patch", "qam-startup.patch"):
        patch(source, name, out)
    headers = ["RDInventoryAdapter.h", "RDStartupGate.h", "RDCapabilities.h"]
    if owner_modern_qa:
        patch(source, "qam-owner-ae-qa.patch", out)
        headers.append("GuardedRefreshCapabilities.h")
    for name in headers:
        shutil.copyfile(ADAPTER / name, source / "include" / name)
    for name in ("rd-header-fixes.patch", "rd-lazy-globals.patch", "rd-og-form-lookup.patch"):
        patch(rd / "include", name, out)
    patch(rd, "rd-compiler-fixes.patch", out)
    patch(sdkroot, "rd-startup-gate.patch", out)
    if owner_modern_qa:
        patch(sdkroot, "rd-owner-ae-qa.patch", out)
    run(["python3", "-B", MODULE / "scripts/prepare-fusion-sdk.py",
         "--dll", fusion, "--output", out / "sdk", "--required-only"], out / "fusion-sdk.log", out)
    sdk_sha = verify_sdk_receipt(out / "sdk", host_sha)
    check_idle()
    common = ["clang-cl", "--target=x86_64-pc-windows-msvc", "-MD", "-O1",
              "/std:c++latest", "/EHsc", "/bigobj", "/permissive-", "/utf-8",
              "-fms-compatibility", "-fms-extensions", "-DWIN32_LEAN_AND_MEAN",
              "-DNOMINMAX", "-DBOOST_STL_INTERFACES_DISABLE_CONCEPTS",
              "-DWINVER=0x0601", "-D_WIN32_WINNT=0x0601", "-DNDEBUG",
              "-DSPDLOG_FMT_EXTERNAL", "-Wno-invalid-offsetof",
              "-Wno-microsoft-include", "-Wno-ignored-qualifiers",
              "-Wno-deprecated-volatile"]
    common += ["-I" + str(rd / "include")] + ["-I" + str(deps / x / "include") for x in DEPENDENCIES]
    common += ["-imsvc" + str(x) for x in includes]
    build_label = VERSION + ("-fusion-experimental" if owner_modern_qa else "")
    client = common + ["-DK2040_QAM_FUSION=1",
        '-DK2040_QUICK_ATTACH_MENU_VERSION="' + build_label + '"',
        "/FI" + str(ADAPTER / "prelude.h")] + [
            "-I" + str(x) for x in (source / "include", source / "fusion",
                                    out / "sdk/include", out / "sdk/imgui")]
    if owner_modern_qa:
        # This enables modern owner-QA admission and read-only capability
        # preflight. The scripted guarded equip/unequip implementation stays excluded.
        client.append("-DK2040_QAM_MODERN_OWNER_QA=1")
    native = common + ["-DZYDIS_STATIC_BUILD", "-DZYCORE_STATIC_BUILD",
                       "/FI" + str(ADAPTER / "prelude.h")]
    resolver = common + ["-DZYDIS_STATIC_BUILD", "-DZYCORE_STATIC_BUILD",
                         "/FI" + str(ADAPTER / "resolver-prelude.h"),
                         "-I" + str(rd / "src/REL"), "-I" + str(ADAPTER)]
    cflags = [x for x in common if not x.startswith(("/std:", "/EH"))] + [
        "/TC", "-DZYDIS_STATIC_BUILD", "-DZYCORE_STATIC_BUILD",
        "-I" + str(deps / "zydis/src")]
    tasks = []
    for f in sorted((source / "src").glob("*.cpp")):
        if f.name not in LEGACY_EXCLUDED:
            tasks.append(("qam-" + f.stem, f, client))
    for f in sorted((source / "fusion").glob("*.cpp")):
        tasks.append(("qam-" + f.stem, f, client))
    for f in sorted((rd / "src").rglob("*.cpp")):
        rel = f.relative_to(rd / "src").as_posix()
        flags = resolver if rel in ("REL/Relocation.cpp", "REL/RuntimeDatabase.cpp",
                                     "F4SE/Impl/WinAPI.cpp") else native
        tasks.append(("rd-" + rel.replace("/", "-").removesuffix(".cpp"), f, flags))
    tasks += [("mmio", deps / "rsm-mmio/src/mmio/mmio.cpp", common),
              ("fmt", deps / "fmt/src/format.cc", common)]
    for name in ("zydis", "zycore"):
        for f in sorted((deps / name / "src").rglob("*.c") if name == "zycore"
                        else (deps / name / "src").glob("*.c")):
            tasks.append((name + "-" + f.stem, f, cflags))
    if len({x[0] for x in tasks}) != len(tasks):
        raise ValueError("Duplicate object names")
    objs = out / "objects"; objs.mkdir()
    logs = out / "logs"; logs.mkdir()
    def compile_one(item):
        check_idle()
        name, f, flags = item
        obj = objs / (name + ".obj")
        run(flags + ["/c", f, "/Fo" + str(obj)], logs / (name + ".log"), out)
        print(name, "PASS", flush=True)
        return obj
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        objects = list(pool.map(compile_one, tasks))
    dll = out / "K2040_Quick_Attach_Menu.dll"
    args = ["lld-link", "/dll", "/out:" + str(dll), "/implib:" + str(out / "QAM-RD.lib"),
            "/delayload:FusionFramework.dll", "/opt:ref", "/opt:icf"]
    args += ["/libpath:" + str(x) for x in libpaths] + [str(x) for x in objects]
    args += [str(out / "sdk/FusionFramework.lib")] + [x + ".lib" for x in (
        "delayimp", "kernel32", "user32", "version", "advapi32", "ole32", "oleaut32",
        "shell32", "psapi", "bcrypt", "crypt32")]
    run(args, out / "link.log", out)
    info = validate_dll(dll, owner_modern_qa=owner_modern_qa)
    (out / "binary-imports.log").write_text(info)
    if recipe_digest() != recipe:
        raise ValueError("Build recipe changed during compilation")
    # The source/dependency trees can change while compiling. Recheck
    # their independent pins, not just the adapter recipe file hashes.
    verify_inputs(deps)
    if digest(fusion) != host_sha or verify_sdk_receipt(out / "sdk", host_sha) != sdk_sha:
        raise ValueError("Fusion host or SDK changed during compilation")
    receipt = {"target": ("Fallout 4 OG + experimental NG/AE owner QA; Fusion QAM + Menu Builder"
                          if owner_modern_qa else "Fallout 4 OG 1.10.163 only; Fusion QAM + Menu Builder"),
               "owner_modern_qa": owner_modern_qa,
               "source_version": VERSION, "rd_revision": pins["rd_revision"],
               "recipe_sha256": recipe,
               "compile_count": len(objects), "fresh_objects": True,
               "dll_sha256": digest(dll), "fusion_host_sha256": host_sha,
               "fusion_sdk_receipt_sha256": sdk_sha,
               "objects": {x.name: digest(x) for x in objects},
               "runtime_acceptance": False}
    (out / "build-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n")
    print("Clean source build:", len(objects), "objects;", receipt["dll_sha256"], flush=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("dependencies", "msvc-sdk", "fusion-dll", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--jobs", type=int, choices=(1, 2), default=2)
    parser.add_argument("--owner-modern-qa", action="store_true",
                        help="Explicit NG/AE owner QA using the manual weapon-switch refresh fallback")
    a = parser.parse_args()
    build(a.dependencies.resolve(), a.msvc_sdk.resolve(),
          a.fusion_dll.resolve(), a.output.resolve(), a.jobs, owner_modern_qa=a.owner_modern_qa)

if __name__ == "__main__":
    try:
        main()
    except (ValueError, RuntimeError, OSError, sp.CalledProcessError) as exc:
        sys.exit(f"FAIL: {exc}")
