# WireGuard (via WSS) para o Wi-Fi IoT do Tenda AC6 — FECHADO 2026-10-30

Testado no aparelho, inclusive reboot.

- Portas LAN: `192.168.51.0/24`, saem pela WAN normalmente.
- Wi-Fi `Lab513` (2.4 GHz, HT20, WPA2-AES, sem PMF): rede `iot`
  `192.168.52.0/24` na bridge `br-iot`, sai **so** pelo WG (`wg_iot`,
  `10.8.0.21`, tabela 51821). Sem forwarding iot->wan: tunel caiu, sem internet.
- Transporte: `wsudp` (WG UDP dentro de WSS/TCP 443) ate o Caddy da VPS,
  SNI `wsudp.rotava.com`, cert Ed25519 proprio (/etc/caddy/wsudp-com na VPS).

## Licoes
- kmods do MESMO build da imagem: o kernel tem DEBUG_SPINLOCK=y; wireguard.ko
  compilado fora (SDK + kernel puro) derrubava o AC6 no `wg setconf`.
  Branch `kmod-wg` (build.yml + CONFIG_PACKAGE_kmod-wireguard=m), modulos em
  ../bundle-v2. Ordem: load-order.
- Rede do lab (Unifesp): bloqueia UDP (sem NTP) e derruba com RST o SNI
  *.internal; *.rotava.com passa. Cert vale desde 2020 (relogio atrasado).
- broadcom.sh exige bridge: rede iot sem bridge deixava o wl0 na br-lan.
  Mudar a rede do Wi-Fi so pega com /etc/init.d/network restart.
- Boot: o wsudp tentava antes da WAN ter IP e esperava ~2 min de timeout TCP
  (tunel em ~5 min). O ac6-wg.init agora espera a rota default antes de
  chamar o wsudp: tunel aberto ~1 min apos o boot (testado com reboot).
- Acesso: VPS -> RK 10.8.0.20 (cabo na LAN do Tenda; a RK sai PELO Tenda)
  -> 192.168.51.1. Ou direto pelo WG em 10.8.0.21.

## Arquivos
Aparelho: /etc/init.d/ac6-wg, /etc/ac6-wg/ (bundle; wg.conf, settings e ca.der
privados, copias em ../private). Ordem: install-base.sh -> handshake ->
enable-wifi-iot.sh. Desfazer: /root/rollback-iot.sh.
