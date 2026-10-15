#!/usr/bin/env python3
"""Testa o login no telnet da tomada com cada tipo de Enter (LF, CR, CR+LF,
CR+NUL), uma conexao nova por variante.

Uso: tn-enter-test.py <ip> [usuario] [senha]
"""
import socket
import sys
import time

ip = sys.argv[1]
user = (sys.argv[2] if len(sys.argv) > 2 else "admin").encode()
pw = (sys.argv[3] if len(sys.argv) > 3 else "admin").encode()


def rd(s):
    out = b""
    try:
        while True:
            out += s.recv(400)
    except OSError:
        pass
    return out


for name, eol in (("LF", b"\n"), ("CR", b"\r"), ("CR+LF", b"\r\n"), ("CR+NUL", b"\r\x00")):
    s = socket.create_connection((ip, 23), 5)
    s.settimeout(1.2)
    time.sleep(0.8)
    rd(s)
    resp = []
    for line in (user, pw, b"help", b"exit"):
        s.sendall(line + eol)
        time.sleep(1.2)
        resp.append(rd(s))
    s.close()
    ok = b"Password" in resp[0] and b"CMD>" in resp[1] and b"cfg" in resp[2]
    print("%-7s %s  %r" % (name, "OK " if ok else "FALHA", resp[:3]))
    time.sleep(1)
