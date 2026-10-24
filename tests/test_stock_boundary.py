#!/usr/bin/env python3
"""Testes reais sobre o blob privado fixado; executam somente ferramentas locais."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from audit_stock import ELF, EXPECTED_SHA256, audit
from prepare_core import PREFIX, prepare

STOCK=ROOT/"private/stock-rootfs/lib/modules/2.6.36.4brcmarm/kernel/drivers/net/wl/wl.ko"

class StockBoundary(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not STOCK.is_file():
            raise RuntimeError("Extraia o módulo original privado antes dos testes")
        cls.raw=STOCK.read_bytes()
        cls.elf=ELF(cls.raw)
        cls.report=audit(STOCK)

    def test_imports_match_binutils(self):
        text=subprocess.check_output(["arm-linux-gnueabi-nm","-u",str(STOCK)],text=True)
        self.assertEqual({l.split()[-1] for l in text.splitlines() if l.strip()},
                         {s["name"] for s in self.report["imports"]})

    def test_reject_invalid_elf(self):
        cases=[self.raw[:100], self.raw[:4]+b"\x02"+self.raw[5:],
               self.raw[:18]+b"\x3e\x00"+self.raw[20:]]
        # Deslocamento da tabela de seções aponta fora do arquivo.
        bad=bytearray(self.raw)
        struct.pack_into("<I",bad,32,len(bad)+1)
        cases.append(bytes(bad))
        for data in cases:
            with self.subTest(size=len(data), header=data[:20]):
                with self.assertRaises((ValueError,struct.error)):
                    ELF(data).report()

    def test_unknown_blob_rejected_before_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp=Path(tmp)
            bad=tmp/"bad.ko"
            bad.write_bytes(self.raw[:-1]+bytes([self.raw[-1]^1]))
            with self.assertRaisesRegex(ValueError,"SHA-256"):
                prepare(bad,tmp/"out","arm-linux-gnueabi-")
            self.assertFalse((tmp/"out").exists())

    def test_namespace_preserves_code_and_relocatable_link(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp=Path(tmp)
            out=tmp/"core"
            manifest=prepare(STOCK,out,"arm-linux-gnueabi-")
            core=ELF((out/"wl_core.o").read_bytes())
            for name in [".text",".text.fastpath",".data",".rodata",".bss"]:
                before=next(s for s in self.elf.sections if s["name"]==name)
                after=next(s for s in core.sections if s["name"]==name)
                self.assertEqual(before["size"],after["size"])
                if before["type"] != 8:
                    self.assertEqual(self.elf.section_data(before["index"]),
                                     core.section_data(after["index"]))
            self.assertTrue(all(s["name"].startswith(PREFIX) for s in core.symbols
                if s["name"] and s["bind"] in (1,2)))
            subprocess.run(["arm-linux-gnueabi-ld","-r","-o",str(tmp/"linked.o"),
                            str(out/"wl_core.o")],check=True,capture_output=True)
            ELF((tmp/"linked.o").read_bytes()).report()
            self.assertEqual(hashlib.sha256(STOCK.read_bytes()).hexdigest(),EXPECTED_SHA256)
            self.assertEqual(manifest["status"],"isolated-object-not-loadable-driver")
            with self.assertRaises(FileExistsError):
                prepare(STOCK,out,"arm-linux-gnueabi-")

if __name__=="__main__":
    unittest.main(verbosity=2)
