#!/usr/bin/env python3
"""Auditoria estática de ELF32 ARM; não carrega ou modifica o módulo."""
import argparse
import bisect
import hashlib
import json
from pathlib import Path
import struct

EXPECTED_SHA256 = "807907f25bae036f16e284b501793df634a74fc59d524abcc3de55117212baae"

class ELF:
    def __init__(self, data):
        self.data = data
        if len(data) < 52 or data[:7] != b"\x7fELF\x01\x01\x01":
            raise ValueError("esperado ELF32 little-endian v1")
        h = self.unpack("<HHIIIIIHHHHHH", 16)
        if h[0] != 1 or h[1] != 40 or h[2] != 1:
            raise ValueError("esperado ET_REL ARM v1")
        if h[7] != 52 or h[10] != 40 or not h[11] or h[12] >= h[11]:
            raise ValueError("cabeçalho/tabela de seções não suportado")
        self.flags = h[6]
        self.sections = []
        for i in range(h[11]):
            s = self.unpack("<IIIIIIIIII", h[5] + i * 40)
            self.sections.append(dict(index=i, name_offset=s[0], type=s[1],
                flags=s[2], offset=s[4], size=s[5], link=s[6], info=s[7],
                align=s[8], entsize=s[9]))
            if s[1] != 8:
                self.take(s[4], s[5])
        names = self.section_data(h[12])
        for s in self.sections:
            s["name"] = self.string(names, s["name_offset"])
        self.symbols = []
        tables = [s for s in self.sections if s["type"] == 2]
        if len(tables) != 1:
            raise ValueError("esperada exatamente uma SYMTAB")
        table = tables[0]
        self.symtab_index = table["index"]
        if table["entsize"] != 16 or table["size"] % 16:
            raise ValueError("SYMTAB inválida")
        strings = self.section_data(table["link"])
        for off in range(table["offset"], table["offset"] + table["size"], 16):
            name, value, size, info, other, shndx = self.unpack("<IIIBBH", off)
            self.symbols.append(dict(name=self.string(strings, name), value=value,
                size=size, bind=info >> 4, type=info & 15, section=shndx))
        self.functions = {}
        for s in self.symbols:
            if s["type"] == 2 and s["section"] < len(self.sections) and s["size"]:
                self.functions.setdefault(s["section"], []).append(s)
        for ss in self.functions.values():
            ss.sort(key=lambda s: s["value"])

    def take(self, off, size):
        if off < 0 or size < 0 or off + size > len(self.data):
            raise ValueError("ELF truncado ou offset fora do arquivo")
        return self.data[off:off + size]

    def unpack(self, fmt, off):
        return struct.unpack(fmt, self.take(off, struct.calcsize(fmt)))

    @staticmethod
    def string(data, off):
        if off >= len(data):
            raise ValueError("offset de string inválido")
        end = data.find(b"\0", off)
        if end < 0:
            raise ValueError("string sem terminador")
        return data[off:end].decode("ascii", errors="strict")

    def section_data(self, index):
        if index >= len(self.sections):
            raise ValueError("índice de seção inválido")
        s = self.sections[index]
        if s["type"] == 8:
            raise ValueError("NOBITS não contém dados")
        return self.take(s["offset"], s["size"])

    def owner(self, section, offset):
        ss = self.functions.get(section, [])
        pos = bisect.bisect_right([s["value"] for s in ss], offset) - 1
        if pos >= 0:
            s = ss[pos]
            if offset < s["value"] + s["size"]:
                return dict(function=s["name"], function_offset=offset-s["value"])
        return {}

    def report(self):
        imports = {i: dict(name=s["name"], binding=s["bind"], references=[])
                   for i,s in enumerate(self.symbols)
                   if s["name"] and s["section"] == 0}
        relocation_count = 0
        for section in self.sections:
            if section["type"] == 4:
                raise ValueError("RELA inesperada neste módulo ARM")
            if section["type"] != 9:
                continue
            if section["link"] != self.symtab_index or section["entsize"] != 8 or section["size"] % 8:
                raise ValueError("tabela de relocação inválida")
            if section["info"] >= len(self.sections):
                raise ValueError("seção alvo inválida")
            target = self.sections[section["info"]]
            for off in range(section["offset"], section["offset"] + section["size"], 8):
                addr, info = self.unpack("<II", off)
                symbol_index = info >> 8
                if symbol_index >= len(self.symbols) or addr >= target["size"]:
                    raise ValueError("relocação fora dos limites")
                relocation_count += 1
                if symbol_index in imports:
                    imports[symbol_index]["references"].append(dict(
                        section=target["name"], offset=addr, arm_relocation=info & 255,
                        **self.owner(target["index"], addr)))
        globals_writable = [s for s in self.symbols
            if s["bind"] in (1,2) and s["type"] == 1
            and 0 < s["section"] < len(self.sections)
            and self.sections[s["section"]]["flags"] & 1]
        modinfo = next((self.section_data(s["index"]) for s in self.sections
                        if s["name"] == ".modinfo"), b"")
        return dict(schema=1, sha256=hashlib.sha256(self.data).hexdigest(),
            bytes=len(self.data), elf_flags=hex(self.flags),
            modinfo=[v.decode("ascii") for v in modinfo.split(b"\0") if v],
            import_count=len(imports), relocation_count=relocation_count,
            imports=sorted(imports.values(), key=lambda s:s["name"]),
            writable_global_objects=globals_writable,
            limitation="Relocations are references, not proof of runtime reachability; inline accesses and resolved/indirect calls require disassembly.")

def audit(path):
    data = Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest() != EXPECTED_SHA256:
        raise ValueError("SHA-256 diferente do wl.ko de fábrica fixado")
    return ELF(data).report()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("module", type=Path)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    try:
        result = audit(a.module)
    except (OSError, ValueError, struct.error) as e:
        p.exit(1, f"auditoria recusada: {e}\n")
    a.output.parent.mkdir(parents=True, exist_ok=True)
    # Não sobrescrever evidência anterior inadvertidamente.
    with a.output.open("x") as f:
        json.dump(result, f, indent=2, ensure_ascii=False)
        f.write("\n")
    print(f"{result['import_count']} imports; {result['relocation_count']} relocações; "
          f"{len(result['writable_global_objects'])} objetos globais graváveis")
    print(a.output)

if __name__ == "__main__":
    main()
