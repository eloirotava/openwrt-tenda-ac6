#!/bin/sh
# Baixa do GPL da Asus (RT-AC1200G+, BCM47189 = familia do BCM53573, wl
# 9.10.178.x) a parte da arvore Broadcom que a casca compila: shared/,
# include/ e common/include, num commit fixo.
# Uso: fetch-brcm.sh <destino>
set -e
ASUS_REPO=https://github.com/clockzhong/ASUSWRT_RT-AC1200GPlus
ASUS_COMMIT=78d1b417a92ce8305e841b9751d4273ad3f4f0c1
SUB=release/src-rt-9.x/src

dst=$1
[ -n "$dst" ] || { echo "uso: $0 <destino>" >&2; exit 1; }
tmp=$(mktemp -d)
git -C "$tmp" init -q
git -C "$tmp" remote add origin "$ASUS_REPO"
git -C "$tmp" sparse-checkout set --no-cone "/$SUB/shared/" "/$SUB/include/" \
	"/$SUB/common/include/"
git -C "$tmp" fetch -q --depth 1 --filter=blob:none origin "$ASUS_COMMIT"
git -C "$tmp" checkout -q FETCH_HEAD
rm -rf "$dst"
mkdir -p "$dst"
mv "$tmp/$SUB/shared" "$tmp/$SUB/include" "$dst/"
mkdir -p "$dst/common"
mv "$tmp/$SUB/common/include" "$dst/common/"
rm -rf "$tmp"

# correcoes da arvore Broadcom para o 6.x (package/kernel/wl-tenda/brcm-patches)
here=$(cd "$(dirname "$0")/.." && pwd)
for p in "$here"/package/kernel/wl-tenda/brcm-patches/*.patch; do
	[ -e "$p" ] || continue
	echo "aplicando $(basename "$p")"
	patch -d "$dst" -p1 --no-backup-if-mismatch < "$p"
done
du -sh "$dst"
