"""Tira o rootfs (segunda particao) de um TRX v1.

Uso: trx-rootfs.py <imagem.trx> <saida.squashfs>
"""
import struct
import sys

d = open(sys.argv[1], "rb").read()
magic, ln, crc, flags, ver, o0, o1, o2 = struct.unpack_from("<4sIIHH3I", d)
assert magic == b"HDR0" and o1, "TRX sem segunda particao"
end = o2 if o2 else ln
open(sys.argv[2], "wb").write(d[o1:end])
print("rootfs 0x%x..0x%x (%d bytes)" % (o1, end, end - o1))
