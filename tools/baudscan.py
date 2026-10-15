#!/usr/bin/env python3
"""Testa velocidades de serial (inclusive nao padrao, via BOTHER) mandando
um comando e mostrando a resposta de cada uma.

Uso: baudscan.py <dev> <cmd> <baud> [baud...]
"""
import array
import fcntl
import os
import select
import sys
import termios
import time

TCGETS2, TCSETS2, BOTHER = 0x802C542A, 0x402C542B, 0o010000
dev, cmd = sys.argv[1], sys.argv[2]
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd)
a[0] = a[1] = a[3] = 0
a[2] = termios.CS8 | termios.CLOCAL | termios.CREAD
termios.tcsetattr(fd, termios.TCSANOW, a)
for baud in map(int, sys.argv[3:]):
    buf = array.array("I", [0] * 11)
    fcntl.ioctl(fd, TCGETS2, buf)
    buf[2] = (buf[2] & ~termios.CBAUD) | BOTHER
    buf[9] = buf[10] = baud
    fcntl.ioctl(fd, TCSETS2, buf)
    termios.tcflush(fd, termios.TCIOFLUSH)
    for ch in cmd.encode() + b"\r":
        os.write(fd, bytes([ch]))
        time.sleep(0.05)
    time.sleep(1.5)
    out = b""
    while select.select([fd], [], [], 0.3)[0]:
        out += os.read(fd, 4096)
    txt = "".join(c if 32 <= ord(c) < 127 else "." for c in out.decode("latin1"))
    print("%7d: %s" % (baud, txt[:90]))
