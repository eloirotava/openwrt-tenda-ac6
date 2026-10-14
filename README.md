# OpenWrt para o Tenda AC6 v1

OpenWrt 25.12 (alvo `bcm53xx`) para o Tenda AC6 v1: BCM53573/BCM47189
(Cortex-A7), 64 MB RAM, 8 MB SPI, switch BCM53125.  Base: o suporte ao
Tenda AC9, que usa o mesmo SoC.

Da NVRAM do aparelho:

| radio | onde | ID | core d11 | PHY | driver |
|---|---|---|---|---|---|
| 5 GHz (`wl0`) | interno ao SoC | 0x43b6 | rev 56 | AC | nenhum aberto (b43 sem AC-PHY) |
| 2.4 GHz (`wl1`) | PCIe | 0x43a9 (BCM43217) | rev 30 | N | b43 + `ucode30_mimo` |

- `dts/` — device tree; `tools/mkdtspatch.py` gera o patch de kernel em
  `patches/kernel/`.
- `device.mk` — perfil de imagem (TRX, igual ao AC9, sem USB).
- `config.seed` — alvo, initramfs e b43.

O `wl.ko` original (9.10.178.27) so traz ucode de verdade para as duas
revs da placa: `d11ucode30_mimo` e `d11ucode56` (os demais sao stubs).
Para extrair no formato do b43 (fora do git, proprietario):

    python3 tools/wlfw.py <rootfs>/lib/modules/2.6.36.4brcmarm/kernel/drivers/net/wl/wl.ko fw \
      u:d11ucode56:ucode56.fw i:d11ac24initvals56:ac24initvals56.fw \
      i:d11ac24bsinitvals56:ac24bsinitvals56.fw \
      i:d11ac24initvals56core1:ac24initvals56core1.fw \
      u:d11ucode30_mimo:ucode30_mimo.fw

Teste: primeiro o initramfs pela RAM (CFE + TFTP), sem gravar.
Recuperacao: CFE (Ctrl-C) + TFTP com cabo; firmware original em
`rotava-wrt/base/tenda-ac6-v1.trx`.
