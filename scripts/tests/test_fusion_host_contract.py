"""Offline host ABI/export fixtures: no Fusion or game execution."""
import hashlib
import importlib.util
from pathlib import Path
import struct
import unittest

ROOT=Path(__file__).resolve().parents[2]
SPEC=importlib.util.spec_from_file_location("prepare_fusion_sdk",ROOT/"scripts/prepare-fusion-sdk.py")
SDK=importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(SDK)

class HostContract(unittest.TestCase):
    def fixture(self,abi=(1<<20)|(99<<10),release=(2<<20)|(2<<10)):
        # Minimal PE-shaped fixture, never executed. One executable and
        # one non-executable section; version getters return constants.
        data=bytearray(4096)
        data[:2]=b"MZ"
        struct.pack_into("<I",data,60,64)
        data[64:68]=b"PE\0\0"
        struct.pack_into("<HHIIIHH",data,68,0x8664,2,0,0,0,240,0x2000)
        struct.pack_into("<H",data,88,0x20b)
        struct.pack_into("<II",data,88+56,0x4000,512)
        struct.pack_into("<I",data,88+108,16)
        struct.pack_into("<II",data,88+112,0x3000,0x100)
        struct.pack_into("<8sIIIIIIHHI",data,328,b".text",0x800,0x1000,0x800,512,0,0,0,0,0x60000020)
        struct.pack_into("<8sIIIIIIHHI",data,368,b".data",0x100,0x3000,0x100,512+0x800,0,0,0,0,0xc0000040)
        for offset,value in [(512,abi),(520,release)]:
            data[offset:offset+6]=b"\xb8"+struct.pack("<I",value)+b"\xc3"
        exports=[("FusionFramework_Version","0x1000"),("FusionFramework_Release","0x1008")]
        exports += [(name,hex(0x1020+i*8)) for i,name in enumerate(SDK.required_host_exports())]
        return data,exports
    def test_exact_inventory(self):
        names=SDK.required_host_exports()
        self.assertEqual(len(names),117)
        self.assertEqual(hashlib.sha256("\n".join(sorted(names)).encode()).hexdigest(),
            "48c97ec6dd865657ae8aaf0713991600765c1cd917d84e8bbb2e3cb080274417")
    def test_abi_not_patch_allowlist(self):
        for abi,release in [((1<<20)|(4<<10),0),((1<<20)|(7<<10)|2,0),
                            ((1<<20)|(99<<10),(2<<20)|(2<<10)),
                            ((1<<20)|(99<<10),(2<<20)|(9<<10)|42)]:
            with self.subTest(abi=abi,release=release):
                d,e=self.fixture(abi,release)
                self.assertEqual(SDK.verify_host_version(d,e),abi)
                SDK.verify_host_exports(d,e)
    def test_wrong_abi_rejected(self):
        for abi in (0,(1<<20)|(3<<10),2<<20):
            d,e=self.fixture(abi)
            with self.assertRaises(ValueError):SDK.verify_host_version(d,e)
    def test_no_legacy_export(self):
        d,e=self.fixture()
        with self.assertRaises(ValueError):SDK.verify_host_version(d,e[1:])
    def test_each_missing_export(self):
        d,e=self.fixture()
        for i in range(2,len(e)):
            with self.subTest(export=e[i][0]):
                with self.assertRaisesRegex(ValueError,"Required callable Fusion export"):
                    SDK.verify_host_exports(d,e[:i]+e[i+1:])
    def test_nonexecutable_export_rejected(self):
        d,e=self.fixture()
        e[2]=(e[2][0],"0x3000")
        with self.assertRaisesRegex(ValueError,"Required callable Fusion export"):
            SDK.verify_host_exports(d,e)

    def test_bad_image_headers_rejected(self):
        for offset,fmt,value in [(0,"<H",0),(60,"<I",0xffffffff),
            (68,"<H",0x14c),(70,"<H",0),(84,"<H",1),(86,"<H",0),
            (88,"<H",0x10b),(144,"<I",0x2000),(148,"<I",128),
            (196,"<I",17),(200,"<I",0),(204,"<I",39),
            (328+20,"<I",4096),(368+12,"<I",0x1000),
            (368+20,"<I",512)]:
            with self.subTest(offset=offset,value=value):
                d,e=self.fixture()
                struct.pack_into(fmt,d,offset,value)
                with self.assertRaises(ValueError):SDK.verify_host_exports(d,e)
        d,e=self.fixture()
        for size in (0,63,80,367,512,2559):
            with self.subTest(size=size):
                with self.assertRaises(ValueError):SDK.verify_host_exports(d[:size],e)

    def test_virtual_tail_and_forwarder_rejected(self):
        d,e=self.fixture()
        # Even with executable permissions, export-directory RVAs are not code.
        struct.pack_into("<I",d,368+36,0x60000020)
        e[2]=(e[2][0],"0x3000")
        with self.assertRaisesRegex(ValueError,"Required callable Fusion export"):
            SDK.verify_host_exports(d,e)
        # Virtual bytes beyond the raw section, and raw alignment padding.
        for vs,rs,rva in ((0x900,0x800,"0x1800"),(0x700,0x800,"0x1700")):
            d,e=self.fixture()
            struct.pack_into("<I",d,328+8,vs)
            struct.pack_into("<I",d,328+16,rs)
            e[2]=(e[2][0],rva)
            with self.assertRaisesRegex(ValueError,"Required callable Fusion export"):
                SDK.verify_host_exports(d,e)

    def test_abi_getter_not_executable_or_truncated(self):
        for addr in ("0x3000","0x17fd","0x0","0x99999999"):
            d,e=self.fixture()
            e[0]=(e[0][0],addr)
            with self.subTest(addr=addr):
                with self.assertRaises(ValueError):SDK.verify_host_version(d,e)
        d,e=self.fixture()
        d[512]=0x90
        with self.assertRaises(ValueError):SDK.verify_host_version(d,e)

    def test_duplicate_exports_rejected(self):
        d,e=self.fixture()
        with self.assertRaisesRegex(ValueError,"Duplicate Fusion export"):
            SDK.verify_host_exports(d,e+[e[2]])

    def test_sdk_pins_reject_unknown_and_modified_download(self):
        pins={"file.h":hashlib.sha256(b"known").hexdigest()}
        SDK.verify_sdk_bytes("file.h",b"known",pins)
        for name,data in (("file.h",b"altered"),("other.h",b"known")):
            with self.assertRaisesRegex(ValueError,"Pinned Fusion SDK input mismatch"):
                SDK.verify_sdk_bytes(name,data,pins)
        self.assertEqual(len(SDK.sdk_pins()),19)
