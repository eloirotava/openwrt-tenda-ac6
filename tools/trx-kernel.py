"""Tira a primeira particao (kernel LZMA) de um TRX v1, para o CFE dar
boot pela RAM com `boot -raw -z`.

Uso: trx-kernel.py <imagem.trx> <saida.lzma>
"""
import struct
import sys
import zlib

d = open(sys.argv[1], "rb").read()
magic, ln, crc, flags, ver, o0, o1, o2 = struct.unpack_from("<4sIIHH3I", d)
assert magic == b"HDR0", "nao e TRX"
assert zlib.crc32(d[12:ln]) ^ 0xFFFFFFFF == crc, "CRC do TRX nao confere"
end = o1 if o1 else ln
k = d[o0:end]
assert k[0] == 0x5d, "kernel nao comeca com cabecalho LZMA"
open(sys.argv[2], "wb").write(k)
print("kernel 0x%x..0x%x (%d bytes) -> %s" % (o0, end, len(k), sys.argv[2]))
