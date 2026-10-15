"""Troca uma palavra (LE, 32 bits) no payload de um uImage e refaz os CRCs.

Uso: uimage-patch.py <entrada> <saida> <offset_no_payload> <valor>
"""
import struct
import sys
import zlib

d = bytearray(open(sys.argv[1], "rb").read())
off, val = int(sys.argv[3], 0), int(sys.argv[4], 0)
size, = struct.unpack_from(">I", d, 12)
old, = struct.unpack_from("<I", d, 64 + off)
struct.pack_into("<I", d, 64 + off, val)
struct.pack_into(">I", d, 24, zlib.crc32(d[64:64 + size]) & 0xffffffff)
struct.pack_into(">I", d, 4, 0)
struct.pack_into(">I", d, 4, zlib.crc32(d[:64]) & 0xffffffff)
open(sys.argv[2], "wb").write(d)
print("payload+0x%x: %08x -> %08x; CRCs refeitos" % (off, old, val))
