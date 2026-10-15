#!/usr/bin/env python3
"""Boot do OpenWrt pela RAM no Tenda AC6 (CFE), pela serial, sem gravar nada.

Uso: cfe-ramboot.py <dev> <ip_placa> <ip_tftp> <arquivo> <log>
Variaveis: ROOTPW (senha do console do firmware atual; padrao Fireitup),
           FIXNET=1 (ao aparecer o shell do OpenWrt: LAN em DHCP e sem DHCP
           server, para nao brigar com o roteador da casa).
So usa `ifconfig` e `boot` no CFE: nunca `flash`/`nvram`.
"""
import os
import select
import sys
import termios
import time

dev, ip, srv, fn, logf = sys.argv[1:6]
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd)
a[0] = a[1] = a[3] = 0
a[2] = termios.CS8 | termios.CLOCAL | termios.CREAD | termios.B115200
a[4] = a[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, a)
log = open(logf, "wb")
buf = b""


def pump(t):
    global buf
    end = time.time() + t
    while time.time() < end:
        if select.select([fd], [], [], 0.05)[0]:
            d = os.read(fd, 4096)
            buf += d
            log.write(d)
            log.flush()


def wait_for(keys, t):
    global buf
    end = time.time() + t
    while time.time() < end:
        pump(0.1)
        for k in keys:
            i = buf.find(k)
            if i >= 0:
                buf = buf[i + len(k):]
                return k
    return None


def typ(line, gap=0.02):
    # linhas curtas e devagar: o eco do CFE embaralha com linha longa
    for ch in line.encode() + b"\r":
        os.write(fd, bytes([ch]))
        pump(gap)


# 1) shell do firmware atual e reboot
typ("")
k = wait_for([b"Control-D for normal startup", b"# ", b"CFE>"], 5)
if k == b"Control-D for normal startup":
    typ(os.environ.get("ROOTPW", "Fireitup"))
    wait_for([b"# "], 10)
if k != b"CFE>":
    typ("reboot")
# 2) Ctrl-C ate o prompt do CFE
end = time.time() + 90
while time.time() < end and b"CFE>" not in buf:
    os.write(fd, b"\x03")
    pump(0.1)
if b"CFE>" not in buf:
    sys.exit("CFE> nao apareceu; veja o log")
pump(1)
buf = b""
# 3) rede e boot pela RAM
typ("ifconfig eth0 -addr=%s -mask=255.255.255.0" % ip)
pump(3)
typ("boot -raw -z -addr=0x8000 -max=0x1800000 -tftp %s:%s" % (srv, fn))
print("boot enviado")
k = wait_for([b"Starting program", b"Error", b"error", b"Timeout", b"failed"], 120)
print("CFE:", k)
if k != b"Starting program":
    pump(3)
    sys.exit("o CFE nao iniciou o kernel; veja o log")
# 4) boot do OpenWrt
k = wait_for([b"Please press Enter to activate this console", b"Kernel panic"], 240)
print("kernel:", k)
if k and os.environ.get("FIXNET") == "1" and b"press Enter" in k:
    typ("")
    pump(1)
    for cmd in ("uci set dhcp.lan.ignore=1",
                "uci set network.lan.proto=dhcp",
                "uci -q delete network.lan.ipaddr",
                "uci -q delete network.lan.netmask",
                "uci commit",
                "/etc/init.d/dnsmasq stop",
                "/etc/init.d/network reload"):
        typ(cmd, 0.01)
        pump(0.5)
    print("rede ajustada (LAN por DHCP, sem DHCP server)")
pump(40)
print("fim; log em", logf)
