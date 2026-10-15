"""Extrai o stub zload (antes do LZMA) de um uImage 'zxrouter' e mostra o
cabecalho de 64 B em palavras de 32 bits.

Uso: zx-stub.py <arquivo> <offset_do_uimage> <saida.bin>
"""
import struct
import sys

d = open(sys.argv[1], "rb").read()
base = int(sys.argv[2], 0)
size, = struct.unpack_from(">I", d, base + 12)
p = d[base + 64:base + 64 + size]
i = p.find(b"\x5d\x00\x00\x80\x00")
open(sys.argv[3], "wb").write(p[:i])
print("stub %d bytes (LZMA em +0x%x)" % (i, i))
for o in range(0, 0x40, 4):
    w, = struct.unpack_from("<I", p, o)
    print("+0x%02x %08x" % (o, w))
