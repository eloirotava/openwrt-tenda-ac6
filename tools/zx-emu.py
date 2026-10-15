"""Emula o stub zload de um uImage 'zxrouter' (MT7628, eCos) com o Unicorn
ate o retorno do LzmaDecode, para ver o codigo de erro sem o aparelho.

Uso: zx-emu.py <arquivo> <offset_do_uimage>
Precisa do pacote 'unicorn'.  Enderecos kseg0/kseg1 viram fisicos no
Unicorn (0x80500000 -> 0x00500000, 0xb0000c00 -> 0x10000c00).
"""
import struct
import sys

from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN
from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_WRITE, UcError
from unicorn.mips_const import (UC_MIPS_REG_PC, UC_MIPS_REG_SP, UC_MIPS_REG_RA,
                                UC_MIPS_REG_V0, UC_MIPS_REG_A0, UC_MIPS_REG_A1,
                                UC_MIPS_REG_A2, UC_MIPS_REG_A3)

d = open(sys.argv[1], "rb").read()
base = int(sys.argv[2], 0)
size, = struct.unpack_from(">I", d, base + 12)
payload = d[base + 64:base + 64 + size]

LOAD = 0x80500000
CALL_LZMA = 0x805001dc
AFTER_LZMA = 0x805001e4
RET = 0x80700000  # ra falso: fim da emulacao

mu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 + UC_MODE_LITTLE_ENDIAN)
mu.mem_map(0x00000000, 8 << 20)          # RAM de 8 MB (kseg0/kseg1)
mu.mem_map(0x10000000, 0x10000)          # registradores do SoC (UART)
mu.mem_write(LOAD & 0x1fffffff, payload)
mu.reg_write(UC_MIPS_REG_SP, 0x80600000)
mu.reg_write(UC_MIPS_REG_RA, RET)
uart = []


def on_write(uc, access, addr, sz, value, data):
    if 0x10000c00 <= addr <= 0x10000c08:
        uart.append(chr(value & 0xff))


trail = []


def on_code(uc, addr, sz, data):
    if not trail or addr != trail[-1] + 4:
        trail.append(addr)
        del trail[:-16]
    else:
        trail[-1] = addr
    if addr == CALL_LZMA:
        a = [uc.reg_read(r) for r in (UC_MIPS_REG_A0, UC_MIPS_REG_A1, UC_MIPS_REG_A2, UC_MIPS_REG_A3)]
        sp = uc.reg_read(UC_MIPS_REG_SP)
        dlen, = struct.unpack("<I", uc.mem_read((a[1]) & 0x1fffffff, 4))
        insz, = struct.unpack("<I", uc.mem_read((sp + 12) & 0x1fffffff, 4))
        print("LzmaDecode(dst=%08x, *dlen=%08x, src=%08x, *insize=%d)" % (a[0], dlen, a[2], insz))
    elif addr == AFTER_LZMA:
        print("LzmaDecode -> %d" % uc.reg_read(UC_MIPS_REG_V0))
        uc.emu_stop()
    elif addr == RET:
        uc.emu_stop()


mu.hook_add(UC_HOOK_MEM_WRITE, on_write)
mu.hook_add(UC_HOOK_CODE, on_code)
try:
    mu.emu_start(LOAD, RET, count=400_000_000)
except UcError as e:
    print("parou em %08x: %s" % (mu.reg_read(UC_MIPS_REG_PC), e))
    print("ultimos PCs:", " ".join("%08x" % x for x in trail))
print("UART: %r" % "".join(uart))
