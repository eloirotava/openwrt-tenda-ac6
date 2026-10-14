"""Confere o kernel que o CFE vai receber: LZMA -> zImage ARM + DTB anexado.

Uso: check-kernel.py <kernel.lzma>   (saida do trx-kernel.py)
"""
import lzma
import struct
import sys

z = lzma.LZMADecompressor(lzma.FORMAT_ALONE).decompress(open(sys.argv[1], "rb").read())
print("descomprimido: %d bytes" % len(z))
magic, start, end = struct.unpack_from("<III", z, 0x24)
assert magic == 0x016F2818, "sem magic de zImage ARM em 0x24"
print("zImage: magic ok, tamanho declarado %d bytes" % (end - start))
dtb = z[end - start:]
assert dtb[:4] == b"\xd0\x0d\xfe\xed", "DTB nao esta logo depois do zImage"
tot, = struct.unpack_from(">I", dtb, 4)
print("DTB anexado: %d bytes, sobra depois dele: %d" % (tot, len(dtb) - tot))
i = dtb.find(b"Tenda AC6 v1")
assert i > 0, "DTB nao e o do AC6"
print("DTB do AC6: ok (model em +0x%x)" % i)
