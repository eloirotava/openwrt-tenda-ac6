#!/usr/bin/env python3
"""Manda comandos por uma serial e imprime a resposta (sem picocom).

Uso: sercmd.py <dev> <baud> <espera_s> <cmd> [cmd...]
"""
import os
import select
import sys
import termios
import time

dev, baud, wait = sys.argv[1], int(sys.argv[2]), float(sys.argv[3])
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd)
sp = getattr(termios, "B%d" % baud)
a[4] = a[5] = sp
a[0] = a[1] = a[3] = 0
a[2] |= termios.CS8 | termios.CLOCAL | termios.CREAD
termios.tcsetattr(fd, termios.TCSANOW, a)
for c in sys.argv[4:]:
    os.write(fd, c.encode() + b"\r")
    time.sleep(wait)
    out = b""
    while select.select([fd], [], [], 0.4)[0]:
        out += os.read(fd, 4096)
    sys.stdout.write(out.decode("latin1"))
    sys.stdout.flush()
