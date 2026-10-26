#!/usr/bin/env python3
"""Check the compiled DTB, including inherited SoC nodes and phandle wiring."""
import argparse
import subprocess

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("dtb")
    a=p.parse_args()
    def get(node,prop,kind="s"):
        return subprocess.check_output(["fdtget","-t",kind,a.dtb,node,prop],text=True).strip()
    def children(node):
        return set(subprocess.check_output(["fdtget","-l",a.dtb,node],text=True).split())
    base="/axi@18000000"
    mac=base+"/ethernet@5000"
    switch=mac+"/mdio/switch@1e"
    ports=switch+"/ports"
    assert get("/","compatible").split()==["tenda,ac6-v1","brcm,bcm53573"]
    assert get("/memory@0","reg","x")=="0 4000000"
    assert get("/chosen","stdout-path")=="serial0:115200n8"
    assert children(ports)=={"port@0","port@1","port@2","port@3","port@5"}
    for n,label in enumerate(["lan1","lan2","lan3","wan"]):
        assert get(ports+f"/port@{n}","label")==label
    assert get(ports+"/port@5","ethernet","x")==get(mac,"phandle","x")
    assert get(mac+"/fixed-link","speed","u")=="100"
    assert get(ports+"/port@5/fixed-link","speed","u")=="100"
    assert get(base+"/pcie@2000","status")=="disabled"
    assert get(base+"/ethernet@b000","status")=="disabled"
    assert get(switch,"status")=="okay"
    print("PASS: DTB model, RAM, console, ports, CPU phandle and disabled secondary devices")

if __name__=="__main__":main()
