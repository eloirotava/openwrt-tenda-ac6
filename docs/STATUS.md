# Compilação somente no GHA — instrução do dono em 2026-10-26
O build local foi interrompido por SIGTERM no grupo 1210170.
Workflow novo em .github/workflows/build-clean-platform.yml; nenhum binário
local será usado no aparelho. O script recusa compilação fora do GHA.

# Atualização — 2026-10-26
O usuário confirmou que a bancada será montada mais tarde.
Prioridade corrigida: plataforma OpenWrt do zero antes da casca.

Implementado suporte novo em platform/: DTS, perfil RAM-only, config seed,
rede cliente DHCP nas quatro portas e coleta de diagnóstico somente leitura.
Usados Linux/OpenWrt upstream e backup original da flash. Nenhum código,
DTS ou patch do porte anterior foi importado.

Verificações concluídas:
- make defconfig reconhece o perfil tenda_ac6-v1.
- kernel 6.12.74 obtido do kernel.org: hash confere com OpenWrt.
- pré-processamento e dtc: PASS, zero avisos.
- modelo, memória, console, topologia, phandle CPU e status: PASS.
- patch de registro DTB aplicado em dry-run: PASS.
- NVRAM ativa: CRC8 0x2f válido, boardnum=ac6.
- scripts shell: sh -n PASS.

Build completo iniciado com dois jobs e nice 19, PID inicial 1210170,
logs e resultado em reports/platform-build/. O primeiro estágio download
também compila ferramentas host de descompressão. Não confundir esse estágio
com kernel/imagem compilados. Consultar o estado atual antes de informar
sucesso. Nada foi publicado nem carregado no AC6.

Ainda pendentes: conclusão do build, inspeção da imagem, boot RAM, Ethernet,
validação PCIe/DMA, depois casca e dois rádios. DTS compilado não prova
que o driver Ethernet funciona. Hipóteses de hardware em docs/PLATFORM.md.

---
## Histórico da preparação de 2026-10-24
# Estado — 2026-10-24
## Feito
- Repositório independente em /root/ac6-casca-clean na VPS, sem remote.
- Clone OpenWrt limpo v25.12.2 no commit de sources.lock.json.
- Extração do wl.ko original, hash conferido.
- Auditoria ELF: 298 imports, 48420 relocações, 213 objetos globais graváveis.
- Núcleo isolado: 4925 símbolos globais renomeados; metadados do módulo antigo
  retirados do caminho. Não contém adaptadores ABI nem implementação de driver.
- GNU ld -r aceita o objeto.
- 4 testes aprovados (10,318 s): imports comparados com nm, ELF inválido,
  hash desconhecido, preservação de código/dados e isolamento/ligação.
- Binários, relatórios e upstream excluídos do controle de versão.
- Nenhuma publicação, modificação do firmware ou acesso aos registradores.

## Evidência que orienta a próxima etapa
skb_push/ pull são referenciados por funções wlc_* do núcleo; não ficam
restritos ao wl_linux antigo. outer_cache tem 123 relocações; isso não
demonstra defeito, mas exige auditoria do contrato de cache. osl_dma_map tem
9 relocações em caminhos de RX/TX. Nomes iguais não demonstram ABI igual.
Objetos globais não são automaticamente bugs: identificar uso, vida e dono.

## Falta
1. Restabelecer bancada: bancada local teve timeout;
   retornou Host is unreachable. Pergunta enviada ao dono; não presumir
   que a serial ainda aponta para o Tenda.
2. Executar referência de fábrica com clientes nas duas bandas.
3. Preparar suporte mínimo da placa no OpenWrt limpo e validar boot RAM.
4. Implementar adaptadores auditados de pacotes, DMA, timers, IRQ e bus,
   substituir callbacks antigos e verificar chamadas diretas/locais.
5. Validar os dois rádios simultaneamente conforme validation.md.

Não carregar private/core-v1/wl_core.o como módulo. init/exit antigos e
wrappers Linux antigos ainda existem sob nomes privados; não devem ser
chamados. O objeto é insumo de desenvolvimento, não firmware.
