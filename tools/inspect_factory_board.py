#!/usr/bin/env python3
"""Read only approved board fields from the checksummed factory NVRAM."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

FIELDS = {"boardnum", "boardtype", "boardrev", "boardflags", "boardflags2",
          "et0phyaddr", "et0mdcport", "vlan1ports", "vlan2ports", "clkfreq",
          "sdram_init", "sdram_config", "reset_gpio", "gpio5", "gpio13", "pmon_ver"}
EXPECTED = "ac89eb843c935a985880eba4a9231a4d16628e50c1e18a8b328b64260609740a"

def inspect(data):
    if hashlib.sha256(data).hexdigest() != EXPECTED:
        raise ValueError("not the pinned original 8 MiB AC6 flash backup")
    offset=0x7f0000
    magic,length=struct.unpack_from("<II",data,offset)
    if magic != 0x48534c46 or not 20 < length <= 65536:
        raise ValueError("invalid NVRAM header")
    crc=0xff
    for b in data[offset+9:offset+length]:
        crc ^= b
        for _ in range(8):
            crc=(crc >> 1) ^ (0xab if crc & 1 else 0)
    if crc != data[offset+8]:
        raise ValueError("NVRAM CRC mismatch")
    fields={}
    for item in data[offset+20:offset+length].split(b"\0"):
        key,sep,value=item.partition(b"=")
        key=key.decode("ascii",errors="replace")
        if sep and key in FIELDS:
            fields[key]=value.decode("ascii",errors="strict")
    if fields.get("boardnum") != "ac6":
        raise ValueError("NVRAM is not labelled ac6")
    return dict(source_sha256=EXPECTED, bytes=len(data), nvram_offset=hex(offset),
                nvram_length=length, crc8=hex(crc), crc_valid=True, fields=fields)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("flash",type=Path)
    a=p.parse_args()
    try:print(json.dumps(inspect(a.flash.read_bytes()),indent=2))
    except (ValueError,OSError,struct.error) as e:p.exit(1,str(e)+"\n")

if __name__=="__main__":main()
