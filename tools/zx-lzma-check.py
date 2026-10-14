"""Confere a carga LZMA de um uImage 'zxrouter' (eCos MT7628).

Uso: zx-lzma-check.py <arquivo> [offset_do_uimage]
O stub zload decodifica props(5)+tamanho(8)+dados a partir do inicio do
blob LZMA (procurado depois do header de 64 B do uImage).
"""
import lzma
import struct
import sys

d = open(sys.argv[1], "rb").read()
base = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0
assert d[base:base + 4] == b"\x27\x05\x19\x56", "sem magic de uImage"
size, = struct.unpack_from(">I", d, base + 12)
p = d[base + 64:base + 64 + size]
i = p.find(b"\x5d\x00\x00")
while i >= 0:
    hdr = p[i:i + 13]
    dic, = struct.unpack_from("<I", hdr, 1)
    usz, = struct.unpack_from("<Q", hdr, 5)
    try:
        out = lzma.LZMADecompressor(lzma.FORMAT_ALONE).decompress(p[i:], max_length=16 << 20)
        print("LZMA em +0x%x: dict %d, tamanho no header %d, decodificado %d -> OK"
              % (i, dic, usz, len(out)))
        break
    except lzma.LZMAError as e:
        print("LZMA em +0x%x: dict %d, tamanho no header %d -> %s" % (i, dic, usz, e))
    i = p.find(b"\x5d\x00\x00", i + 1)
print("payload %d bytes, fim do LZMA ate o fim do payload" % len(p))
