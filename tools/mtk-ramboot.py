#!/usr/bin/env python3
"""Boot por TFTP na RAM em U-Boot 1.1.3 da MediaTek/Ralink, pela serial,
a partir do console do firmware em execucao.  Vai pela linha de comando
(opcao 4 do menu): setenv ipaddr/serverip, tftpboot, bootm.  Sem saveenv.

Uso: mtk-ramboot.py <dev> <baud> <ip_placa> <ip_servidor> <arquivo> <addr> <log>
(o menu "1" carrega em 0x80a00000, alem da RAM de placas com 8 MB)
"""
import os
import select
import sys
import termios
import time

dev, baud, ip, srv, fn, addr, logf = sys.argv[1:8]
fd = os.open(dev, os.O_RDWR | os.O_NOCTTY)
a = termios.tcgetattr(fd)
a[4] = a[5] = getattr(termios, "B" + baud)
a[0] = a[1] = a[3] = 0
# do zero: um flag velho (ex.: BOTHER do baudscan) prende a velocidade errada
a[2] = termios.CS8 | termios.CLOCAL | termios.CREAD | getattr(termios, "B" + str(baud))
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


def wait_for(s, t):
    global buf
    end = time.time() + t
    while time.time() < end:
        pump(0.1)
        i = buf.find(s)
        if i >= 0:
            buf = buf[i + len(s):]
            return True
    return False


def typ(line):
    # U-Boot le a serial por polling: um byte por vez, devagar
    for ch in line.encode() + b"\r":
        os.write(fd, bytes([ch]))
        pump(0.03)


# WAIT=1: so espera o menu (religar a placa na mao).  Assim o firmware da
# flash nao roda antes, e o I-cache comeca limpo: o U-Boot 1.1.3 nao
# invalida o I-cache antes de saltar para uma imagem standalone, e o stub
# que ja rodou no mesmo endereco fica no cache (o novo da "ZzE").
if os.environ.get("WAIT") != "1":
    os.write(fd, b"\r")
    pump(0.5)
    os.write(fd, b"up\r")
    pump(0.5)
    os.write(fd, b"up\r")
    pump(0.5)
    os.write(fd, b"reboot\r")
if not wait_for(b"Please choose the operation", int(os.environ.get("MENU_WAIT", "180"))):
    sys.exit("menu do U-Boot nao apareceu")
for _ in range(30):
    os.write(fd, b"4")
    pump(0.1)
    if b"You choosed 4" in buf:
        break
if not wait_for(b"#", 15):
    sys.exit("prompt do U-Boot nao apareceu")
pump(0.5)
pre = [c for c in os.environ.get("PRE", "").split(";") if c.strip()]
for cmd in pre + ["setenv ipaddr " + ip, "setenv serverip " + srv,
                  "tftpboot " + addr + " " + fn]:
    typ(cmd)
    pump(1)
if not wait_for(b"Bytes transferred", 60):
    sys.exit("tftp nao terminou; veja o log")
pump(1)
# GO=<entrada>: o arquivo e a carga crua (sem header uImage) carregada em
# kseg1 (0xa...), direto na RAM sem passar pelo D-cache; salta com go.
# O bootm copia pelo D-cache e o salto pode pegar linhas ainda nao gravadas.
if os.environ.get("GO"):
    typ("go " + os.environ["GO"])
    print("go enviado; acompanhando o boot")
else:
    typ("bootm " + addr)
    print("bootm enviado; acompanhando o boot")
pump(90)
print("fim; log em", logf)
