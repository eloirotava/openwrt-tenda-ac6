#!/bin/sh
# Teste rapido do userland da imagem em chroot (qemu-arm-static).
# Uso, de fora: copiar para <rootfs>/tmp e rodar
#   chroot <rootfs> /usr/bin/qemu-arm-static /bin/sh /tmp/smoke-chroot.sh
export PATH=/usr/sbin:/usr/bin:/sbin:/bin
set -x
busybox | head -1
uname -m
apk --version
iw --version
cat /etc/openwrt_release | grep DESCR
ls /etc/board.d/
grep -n -B2 -A3 "tenda" /etc/board.d/02_network
ls /lib/netifd/wireless/
ls /lib/firmware/b43/
