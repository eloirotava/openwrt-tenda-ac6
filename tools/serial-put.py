#!/usr/bin/env python3
"""Manda um arquivo para uma maquina com shell na serial (sem base64/tftp),
em blocos de `printf '\\NNN...' >> destino`, esperando o prompt a cada bloco.

Uso: serial-put.py <dev> <baud> <arquivo_local> <destino_remoto>
"""
import os
import select
import sys
import termios
import time

dev, baud, src, dst = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd)
sp = getattr(termios, "B%d" % baud)
a[0] = a[1] = a[3] = 0
a[2] = termios.CS8 | termios.CLOCAL | termios.CREAD | sp
a[4] = a[5] = sp
termios.tcsetattr(fd, termios.TCSANOW, a)
buf = b""


def cmd(line, timeout=10):
    global buf
    buf = b""
    os.write(fd, line.encode() + b"\r")
    end = time.time() + timeout
    while time.time() < end:
        if select.select([fd], [], [], 0.05)[0]:
            buf += os.read(fd, 4096)
            if buf.rstrip().endswith(b"#"):
                return True
    return False


data = open(src, "rb").read()
cmd(": > %s" % dst)
step = 48
for i in range(0, len(data), step):
    chunk = "".join("\\%03o" % b for b in data[i:i + step])
    if not cmd("printf '%s' >> %s" % (chunk, dst)):
        sys.exit("sem prompt no bloco %d" % (i // step))
    sys.stdout.write("\r%d/%d" % (min(i + step, len(data)), len(data)))
    sys.stdout.flush()
cmd("wc -c %s" % dst)
print("\n" + buf.decode("latin1").strip())
