# Fronteira entre o binário e o kernel
Decisões para a implementação nova:
1. Não entregar struct sk_buff, net_device, timer_list ou estruturas privadas
   do kernel moderno diretamente ao código compilado para Linux 2.6.36.
2. Tipos e offsets do ABI antigo devem ser medidos no binário e acompanhados
   de evidência. Não usar headers de outra versão Broadcom como prova de ABI.
3. Cada rádio tem contexto, device DMA, IRQ, filas, timers e estado de teardown.
   Recursos comuns do SoC e registros globais do blob exigem propriedade e
   sincronização explícitas; não presumir que tudo pode ser duplicado.
4. Usar a API DMA no device correto. Registrar endereço CPU, físico e DMA,
   tamanho, direção e dono. Verificar dma_mapping_error. Map/unmap devem
   corresponder em device, tamanho e direção. Não mascarar endereços para
   imitar a janela shadow da fábrica.
5. Não importar as alterações experimentais antigas de PMU, CCI/GCI,
   dma-coherent ou RAM. Primeiro documentar o mapeamento efetivo e confrontar
   com os requisitos do hardware.
6. Interrupções, trabalho diferido e timers têm contratos de contexto distintos.
   Não cobrir o blob inteiro com um lock global como substituto da auditoria.
7. A nova camada deve possuir probe/remove, abertura/fechamento e teardown;
   o init_module antigo não pode ser chamado para registrar drivers 2.6.36.
8. Não resolver imports desconhecidos com stubs que retornam sucesso. Um caminho
   necessário ainda não implementado deve falhar explicitamente.
9. Autoload e ativação automática de Wi-Fi ficam desligados na fase de bancada.

## Hipóteses ainda abertas
- Mapeamento e coerência DMA: RAM em 0 vs shadow em 0x80000000, janelas PCIe.
- Estado global do blob ou das bibliotecas compartilhadas entre as instâncias.
- Corrupção na representação antiga dos pacotes / buffers.
- Contextos e sincronização de IRQ, timers e tarefas diferidas.
- Recursos comuns de clock/reset/PMU.

O histórico de um rádio funcionar isoladamente não elimina nenhuma dessas
classes. Aplicar valores de registradores em runtime também não equivale a
configurar toda a plataforma corretamente desde o boot.

## Plataforma conhecida pelos registros
AC6 v1, BCM53573/BCM47189, 64 MiB RAM, 8 MiB flash.
5 GHz: d11 interno BCMA rev56, AC-PHY rev24, rádio 20693.
2,4 GHz: BCM43217 no PCIe, d11 rev30; reset do endpoint associado ao GPIO15.
Confirmar novamente no aparelho antes da primeira imagem de teste.
Não identificar banda pelo nome wl0/wl1: a ordem variou nos testes anteriores.
