# Validação incremental
## Fase 0 — referência no firmware original
Confirmar modelo, versão, uptime e os dois rádios. Garantir um único leitor
da serial; preservar o log bruto. Confirmar clientes de 2,4 e 5 GHz disponíveis.
Não mover o cliente Wi-Fi para a rede de gestão no namespace principal.

Executar, registrando início/fim, canal, cliente, bytes, perda e uptime:
- 2,4 GHz sozinho sob tráfego.
- 5 GHz sozinho sob tráfego.
- Dois rádios ativos, sem clientes.
- Dois ativos, tráfego somente no 2,4 e depois somente no 5.
- Tráfego nos dois simultaneamente, em ambos os sentidos.
Primeira triagem de 10 minutos; casos aprovados seguem por pelo menos 60 min.
PASS requer tráfego comprovado em cada banda, não apenas SSID ou interface UP.

## Fase 1 — OpenWrt mínimo
Boot por RAM; serial e Ethernet funcionais; sem Wi-Fi autocarregado.
Validar RAM, mapa PCIe, DMA e IRQ antes de conectar o blob ao hardware.
Nenhum teste grava bootloader ou NVRAM de calibração.

## Fase 2 — casca
Repetir a matriz da fase 0 a cada alteração estrutural relevante.
Registrar transição exata: probe, attach, up, associação, início de RX/TX.
Contadores e rastro por rádio, com identificação de contexto e último evento.
Desligar um rádio não deve liberar recursos ainda pertencentes ao outro.

## Fase 3 — candidato
WPA2 nas duas bandas, tráfego simultâneo prolongado, ciclos de down/up,
reinicializações e partidas a frio. Uma hora serve como triagem, não como
garantia de estabilidade. Explicar duração e limites de cada ensaio.

## Situação em 2026-10-24
O host de bancada não respondeu na LAN local.
Portanto referência de fábrica, serial e clientes AINDA NÃO verificados.
Nenhum teste de rádio ou alteração de firmware foi realizado nesta rodada.
