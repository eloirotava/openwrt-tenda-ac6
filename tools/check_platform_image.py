#!/usr/bin/env python3
"""Check the RAM image envelope and the DTB actually appended to zImage."""
import hashlib
import json
import lzma
from pathlib import Path
import struct
import subprocess
import sys

directory,report=map(Path,sys.argv[1:3])
images=list(directory.glob("*tenda_ac6-v1*initramfs*.lzma"))
if len(images)!=1:raise SystemExit(f"expected one AC6 RAM image, found {len(images)}")
image=images[0]
data=image.read_bytes()
# Bound both compressed and decompressed data; fit first-stage RAM experiment.
if not 0<len(data)<24*1024*1024:raise SystemExit("compressed image outside 24 MiB budget")
decoder=lzma.LZMADecompressor(format=lzma.FORMAT_ALONE)
raw=decoder.decompress(data,max_length=48*1024*1024+1)
if len(raw)>48*1024*1024 or not decoder.eof or decoder.unused_data:
    raise SystemExit("invalid/oversized LZMA stream")
if len(raw)<48 or struct.unpack_from("<I",raw,0x24)[0]!=0x016f2818:
    raise SystemExit("missing ARM zImage header")
start,end=struct.unpack_from("<II",raw,0x28)
size=end-start
if not 48<=size<=len(raw)-40:raise SystemExit("invalid zImage size or absent appended DTB")
dtb=raw[size:]
if dtb[:4]!=bytes.fromhex("d00dfeed"):raise SystemExit("DTB missing at exact end of zImage")
total=struct.unpack_from(">I",dtb,4)[0]
if total!=len(dtb):raise SystemExit("unexpected bytes after appended DTB")
report.mkdir(parents=True,exist_ok=True)
dtb_path=report/"image.dtb"
dtb_path.write_bytes(dtb)
subprocess.run([sys.executable,str(Path(__file__).with_name("check_platform_dtb.py")),str(dtb_path)],check=True)
result=dict(image=image.name,sha256=hashlib.sha256(data).hexdigest(),
            compressed_bytes=len(data),zimage_bytes=size,dtb_bytes=total,
            runtime_validated=False)
(report/"image-verification.json").write_text(json.dumps(result,indent=2)+"\n")
print(json.dumps(result,indent=2))
