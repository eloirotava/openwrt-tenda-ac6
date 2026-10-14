# Boot do OpenWrt pela RAM (sem gravar)

Do CFE do proprio AC6 (descomprimido com `tools/cfe-unpack.py`): o boot da
flash e `boot -raw -z -addr=<os_ram_addr> -max=... flash0.os:`; `-z`
descomprime LZMA, o mesmo formato do kernel do bcm53xx
(`kernel-bin | append-dtb | lzma-d16`).

Na Banana Pi (serial do Tenda em /dev/ttyUSB0, TFTP em /srv/tftp):

1. Kernel da initramfs sem o cabecalho TRX:

       python3 tools/trx-kernel.py \
         openwrt-bcm53xx-generic-tenda_ac6-v1-initramfs-kernel.bin \
         /srv/tftp/ac6-initramfs.lzma

2. Cabo de rede do Tenda numa LAN (para o CFE falar com a bpi).
3. Reboot do Tenda e Ctrl-C a partir de ~4 s -> `CFE>`.
4. No CFE (linhas curtas; o eco embaralha com linha longa):

       ifconfig eth0 -addr=192.168.1.250 -mask=255.255.255.0
       boot -raw -z -addr=0x8000 -max=0x1800000 -tftp 192.168.1.195:ac6-initramfs.lzma

5. Se o boot nao subir, um reboot volta ao firmware gravado.

Conferir no 1o boot: qual porta de CPU do switch passa trafego (5 ou 8),
LEDs/botoes, `b43` no 2.4 (dmesg + `iw phy`).  Nada de `flash` nem
`nvram commit` no CFE nesta fase.
