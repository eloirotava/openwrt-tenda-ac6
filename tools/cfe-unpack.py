"""Acha e descomprime o CFE (LZMA) no inicio de um dump de flash.

Uso: cfe-unpack.py <dump> <saida>
"""
import lzma
import sys

d = open(sys.argv[1], "rb").read()[:0x40000]
for i in range(len(d) - 13):
    if d[i] != 0x5d or d[i + 1:i + 3] != b"\0\0":
        continue
    try:
        out = lzma.LZMADecompressor(lzma.FORMAT_ALONE).decompress(d[i:], max_length=8 << 20)
    except lzma.LZMAError:
        continue
    if len(out) > 0x10000:
        open(sys.argv[2], "wb").write(out)
        print("LZMA em 0x%x -> %d bytes" % (i, len(out)))
        break
