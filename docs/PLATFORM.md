# Plataforma AC6 reconstruída — 2026-10-26
Esta etapa usa OpenWrt upstream d266501ad6188cce279a487b1ce61f4f327cd496 e
Linux 6.12.74. Não importa DTS, patches de drivers, scripts de inicialização
ou configuração de rede do porte anterior.

## O que foi escrito
- platform/bcm53573-tenda-ac6-v1.dts: descrição de placa nova sobre o dtsi do
  SoC Linux upstream. 64 MiB, console serial, ligação MII/100 e switch CPU5.
- platform/device.mk: perfil apenas initramfs LZMA; nenhuma imagem de flash.
- platform/config.seed: sem driver Wi-Fi, casca, servidor DHCP ou LuCI.
- Rede de laboratório: bridge das quatro portas, cliente DHCP. Não atua
  como servidor DHCP na rede existente.
- ac6-platform-report: coleta somente leitura de memória, IRQs, dispositivos,
  rede e dmesg. Não acessa registradores via devmem nem escreve NVRAM.
- tools/apply_platform.py: aplica somente esses arquivos ao commit fixado.
- tools/build_platform.sh: build privado, dois jobs, lock e registro de saída.

## Evidências próprias
Backup original: tenda-ac6-mtd0-20261012.bin, 8388608 bytes,
SHA-256 ac89eb843c935a985880eba4a9231a4d16628e50c1e18a8b328b64260609740a.
Blocos com cabeçalho NVRAM FLSH em 0x400 (defaults CFE) e 0x7f0000:
boardnum=ac6; boardtype=0x0780; boardrev=0x1252; et0phyaddr=30;
vlan1ports=0 1 2 5*; vlan2ports=3 5; clkfreq=900,392.
A coleta imprime apenas uma lista permitida de campos, sem senhas/MACs/SSID.

Esses valores sustentam a numeração lógica das portas e o MDIO de gestão.
Não demonstram isoladamente o modelo exato do switch, o caminho DMA ou
os tempos de reset. O binding bcm5325/MII/100 é hipótese de integração
a validar no ID do hardware e no boot; não é resultado de teste novo.
64 MiB e console 115200 também devem ser conferidos na sessão CFE.
A ordem física das portas só será confirmada com cabo.

## Limites deliberados deste primeiro experimento
Nenhuma alteração própria em PMU, CCI, GCI, offset de RAM, DMA ou drivers
Ethernet. As alterações da distribuição OpenWrt upstream continuam fazendo
parte da base: zero patches do porte antigo não significa Linux sem patches.
O dtsi genérico descreve BCM53125, CPU8 e um segundo MAC. A placa nova
substitui a topologia declarativa; não presume que isso basta para Ethernet
funcionar. Os flags de bgmac dependentes do package ID serão confrontados
com os logs de hardware antes de qualquer correção imperativa.

PCIe, MAC secundário e USB têm status disabled nesta primeira descrição.
A efetividade de status em dispositivos descobertos via BCMA deve ser
conferida no driver e no boot; não confundir a propriedade DT com prova
de que o core não foi tocado. Não há pacote de Wi-Fi na imagem.
LEDs/botões e reset PCIe ainda não são configurados: não escrever GPIOs
por analogia com AC9. Flash mantém a descoberta upstream; não criar mapa
fixo de partições sem validar CFE/NVRAM. Não executar sysupgrade.

## Próximas validações no hardware
1. Confirmar identidade e memória pelo CFE e capturar serial exclusiva.
2. Boot RAM; conferir DT efetivo, memória, timer, MTD, Ethernet e switch.
3. Verificar CPU port, tráfego/pings com tamanhos diferentes e checksums.
4. Só então habilitar PCIe/reset do rádio e comparar DMA/IRQs com a fábrica.
5. Integrar casca apenas depois da plataforma testada.

Configuração e DTB compilados são verificações de build, não prova de boot.

## Verificações adicionais
O bloco ativo em 0x7f0000 passou na verificação CRC8 (0x2f). O bloco
de defaults em 0x400 tem CRC armazenado 0xff e não foi aceito como
bloco com checksum válido. A evidência principal é a NVRAM ativa.

O Linux 6.12.74 em drivers/bcma/main.c verifica of_device_is_available
antes de registrar os cores. Isso sustenta status=disabled nesta etapa.
Em include/linux/bcma/bcma.h, BCMA_PKG_ID_BCM47189 vale 1; não assumir
que todo BCM53573 usa esse package e exige RGMII. O package real deve
ser registrado no boot.
