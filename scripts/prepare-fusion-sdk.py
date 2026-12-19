#!/usr/bin/env python3
"""Prepare external, private build inputs for the Fusion QAM prototype.

No Fusion binaries, headers, or artwork are redistributed by this project.
Run in a disposable build directory with an independently installed Framework.
"""
from pathlib import Path
import argparse
import hashlib
import json
import re
import struct
import subprocess
import urllib.request
from concurrent.futures import ThreadPoolExecutor

FUSION_REV = "150e4f4354b79282edcc1d1bf36ba7b17215dbfd"
IMGUI_TAG = "v1.92.7"
FUSION_VERSION = (1 << 20) | (4 << 10)
# This is the advertised legacy ABI, not a release-version allowlist.
IMPORT_HEADER = Path(__file__).resolve().parents[1] / "fusion/FusionHostImports.h"

def required_host_exports():
    names = re.findall(r'^\s*"([^"]+)",$', IMPORT_HEADER.read_text(), re.M)
    if not names or len(set(names)) != len(names):
        raise ValueError("Invalid required Fusion export inventory")
    return tuple(names)

FUSION_HEADERS = (
    "FusionUI.h", "Abi.h", "Common.h", "CssFilter.h", "Texture.h",
    "Settings.h", "Tasks.h", "modern/Theme.h", "modern/Skin.h",
    "modern/SkinWidgets.h", "Keybindings.h", "fo4/HudGame.h",
)

class HostImage:
    """Bounded PE32+ section view; no execution or third-party PE parser."""
    def __init__(self, data):
        self.data = data
        if len(data) < 64 or data[:2] != b"MZ":
            raise ValueError("Invalid DOS header")
        pe = struct.unpack_from("<I", data, 60)[0]
        if pe < 64 or pe + 24 > len(data) or data[pe:pe+4] != b"PE\0\0":
            raise ValueError("Invalid PE header")
        machine, count, _, _, _, opt, flags = struct.unpack_from("<HHIIIHH", data, pe+4)
        start = pe+24+opt
        if machine != 0x8664 or not flags & 0x2000 or not 1 <= count <= 96 or opt < 120 or start+40*count > len(data):
            raise ValueError("Expected Windows x64 Framework DLL")
        if struct.unpack_from("<H", data, pe+24)[0] != 0x20b:
            raise ValueError("Expected PE32+ optional header")
        image_size, header_size = struct.unpack_from("<II", data, pe+24+56)
        directories = struct.unpack_from("<I", data, pe+24+108)[0]
        if not image_size or not start+40*count <= header_size <= len(data) or header_size > image_size:
            raise ValueError("Invalid PE image/header size")
        if not directories or directories > (opt-112)//8:
            raise ValueError("Missing or invalid export directory")
        export, size = struct.unpack_from("<II", data, pe+24+112)
        if not export or size < 40 or export+size > image_size:
            raise ValueError("Invalid export directory range")
        self.export_range = (export, export+size)
        self.sections = []
        raw_ranges, virtual_ranges = [], []
        for i in range(count):
            _, vs, va, rs, offset, _, _, _, _, flags = struct.unpack_from("<8sIIIIIIHHI", data, start+40*i)
            mapped = max(vs, rs)
            if va < header_size or va+mapped > image_size or (rs and (offset < header_size or offset+rs > len(data))):
                raise ValueError("Invalid PE section bounds")
            if mapped:
                virtual_ranges.append((va, va+mapped))
            if rs:
                raw_ranges.append((offset, offset+rs))
            self.sections.append((va, min(rs, vs or rs), offset, flags))
        for ranges in (raw_ranges, virtual_ranges):
            ranges.sort()
            if any(a[1] > b[0] for a, b in zip(ranges, ranges[1:])):
                raise ValueError("Overlapping PE sections")
        if self.file_offset(export, size) is None:
            raise ValueError("Export directory is not backed by file bytes")

    def file_offset(self, rva, size, executable=False):
        if rva <= 0 or size <= 0:
            return None
        if executable and rva < self.export_range[1] and rva+size > self.export_range[0]:
            return None  # forwarder string, never callable
        for va, backed, offset, flags in self.sections:
            if va <= rva and rva+size <= va+backed:
                if executable and not flags & 0x20000000:
                    return None
                return offset+rva-va
        return None

    def version(self, exports, symbol):
        rva = exports.get(symbol)
        offset = None if rva is None else self.file_offset(rva, 6, executable=True)
        if offset is not None:
            code = self.data[offset:offset+6]
            # Audited constant-return legacy ABI export, never execute a DLL
            # during the build. Unknown instruction forms need review.
            if code[0] == 0xB8 and code[5] == 0xC3:
                return struct.unpack_from("<I", code, 1)[0]
        return None


def export_addresses(exports):
    addresses = {}
    for name, addr in exports:
        if name in addresses:
            raise ValueError("Duplicate Fusion export: " + name)
        addresses[name] = int(addr, 16)
    return addresses


def exported_version(data, exports, symbol):
    return HostImage(data).version(export_addresses(exports), symbol)


def require_abi(image, addresses):
    installed = image.version(addresses, "FusionFramework_Version")
    if installed is None or installed >> 20 != FUSION_VERSION >> 20 or installed < FUSION_VERSION:
        raise ValueError("Fusion host does not advertise the required 1.4+ legacy ABI")
    return installed


def require_exports(image, addresses):
    for name in required_host_exports():
        if image.file_offset(addresses.get(name, 0), 1, executable=True) is None:
            raise ValueError("Required callable Fusion export missing or invalid: " + name)


def verify_host_version(data, exports):
    return require_abi(HostImage(data), export_addresses(exports))


def verify_host_exports(data, exports):
    require_exports(HostImage(data), export_addresses(exports))


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def sdk_pins():
    return json.loads((Path(__file__).resolve().parent / "rd/fusion-sdk-pins.json").read_text())


def verify_sdk_bytes(name, data, pins):
    if name not in pins or hashlib.sha256(data).hexdigest() != pins[name]:
        raise ValueError("Pinned Fusion SDK input mismatch: " + name)


def prepare(dll, out, *, required_only=False):
    if out.exists() and any(out.iterdir()):
        raise ValueError("SDK output must be empty")
    data = dll.read_bytes()
    host_sha = hashlib.sha256(data).hexdigest()
    image = HostImage(data)
    listing = subprocess.check_output(["llvm-readobj", "--coff-exports", str(dll)], text=True)
    if digest(dll) != host_sha:
        raise ValueError("Fusion host changed during export inspection")
    exports = re.findall(r"Name: (\S+)\s+RVA: (0x[0-9A-Fa-f]+)", listing)
    addresses = export_addresses(exports)
    abi = require_abi(image, addresses)
    require_exports(image, addresses)
    release = image.version(addresses, "FusionFramework_Release")
    print(f"Host advertised ABI: {abi:#x}; release: {release if release is not None else 'not reported'}; all required exports callable.")
    # The audited RD recipe only needs its 117 callable imports. Preserve
    # the complete export library for the separate legacy XMake recipe.
    names = required_host_exports() if required_only else tuple(addresses)
    rows = ["LIBRARY FusionFramework.dll", "EXPORTS"]
    for name in names:
        if not re.fullmatch(r"[A-Za-z0-9_?$@<>]+", name):
            raise ValueError("Unsupported export name")
        rva = addresses[name]
        rows.append("    " + name + ("" if image.file_offset(rva, 1, executable=True) is not None else " DATA"))
    out.mkdir(parents=True, exist_ok=True)
    fusion = f"https://raw.githubusercontent.com/Bryant-21/fusion-framework-fo4/{FUSION_REV}/"
    imgui = f"https://raw.githubusercontent.com/ocornut/imgui/{IMGUI_TAG}/"
    files = [(fusion+"include/fusionui/"+h, out/"include/fusionui"/h) for h in FUSION_HEADERS]
    files += [(fusion+"include/fusionframework/"+h, out/"include/fusionframework"/h)
              for h in ("InputHandlers.h", "Version.h")]
    files += [(fusion+"LICENSE", out/"Fusion-LICENSE"), (fusion+"THIRD_PARTY.md", out/"Fusion-THIRD_PARTY.md")]
    files += [(imgui+h, out/"imgui"/h) for h in ("imgui.h", "imconfig.h", "LICENSE.txt")]
    pins = sdk_pins()
    if {dest.relative_to(out).as_posix() for _, dest in files} != set(pins):
        raise ValueError("Pinned Fusion SDK inventory mismatch")
    def download(pair):
        url, dest = pair
        with urllib.request.urlopen(url, timeout=30) as response:
            data = response.read()
        verify_sdk_bytes(dest.relative_to(out).as_posix(), data, pins)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(data)
    with ThreadPoolExecutor(max_workers=4) as executor:
        list(executor.map(download, files))
    definition = out/"FusionFramework.def"
    definition.write_text("\n".join(rows)+"\n")
    library = out/"FusionFramework.lib"
    subprocess.run(["llvm-dlltool", "-m", "i386:x86-64", "-d", str(definition), "-l", str(library)], check=True)
    if digest(dll) != host_sha:
        raise ValueError("Fusion host changed during SDK preparation")
    receipt = {"host_sha256":host_sha, "legacy_abi":abi, "release":release,
               "required_only":required_only, "library_exports":len(names),
               "files":{f.relative_to(out).as_posix():digest(f) for _,f in files+[(None,definition),(None,library)]}}
    (out/"sdk-receipt.json").write_text(json.dumps(receipt,indent=2)+"\n")
    print(f"Prepared pinned public headers and {len(names)} of {len(exports)} installed exports.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dll", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--required-only", action="store_true", help="Link only the audited RD import inventory")
    args = parser.parse_args()
    prepare(args.dll.resolve(strict=True), args.output.resolve(), required_only=args.required_only)
