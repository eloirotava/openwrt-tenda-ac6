# AC6 v1: casca nova para wl
Objetivo: OpenWrt com kernel moderno e os DOIS rádios estáveis, reutilizando
o núcleo do wl.ko de fábrica através de uma camada de compatibilidade nova.

Estado: suporte de placa novo implementado e DTB validado; build completo
da imagem RAM iniciado em 2026-10-26. Ainda não existe driver novo
carregável nem imagem validada no aparelho. Nenhum arquivo da implementação anterior
foi copiado para esta árvore. Os registros anteriores são referência, não
prova de funcionamento da versão nova.

## Insumos fixados
- OpenWrt: v25.12.2, commit d266501ad6188cce279a487b1ce61f4f327cd496.
- Módulo: wl 9.10.178.27, ELF32 ARM EABI5, kernel 2.6.36.4brcmarm.
- SHA-256: 807907f25bae036f16e284b501793df634a74fc59d524abcc3de55117212baae.
- Extraído do TRX privado já disponível; não baixar outro módulo por semelhança.
- upstream/ é clone independente da base, sem os patches da casca antiga.
- private/ e reports/ não entram no git. Não há remote de publicação.

## Auditoria
python3 tools/audit_stock.py private/stock-rootfs/lib/modules/2.6.36.4brcmarm/kernel/drivers/net/wl/wl.ko --output reports/stock-abi.json

O relatório associa imports a referências de relocação e às funções que as
contêm, e lista objetos graváveis globais. Isso NÃO é um grafo completo:
chamadas indiretas, acessos inline e chamadas resolvidas sem relocação exigem
inspeção do código de máquina. Um símbolo com o mesmo nome no kernel moderno
não demonstra compatibilidade de ABI.

Ver docs/architecture.md e docs/validation.md.

## Preparação isolada (ainda sem adaptadores ABI)
python3 tools/prepare_core.py private/stock-rootfs/lib/modules/2.6.36.4brcmarm/kernel/drivers/net/wl/wl.ko --output-dir private/core-v1

Cada destino precisa ser novo. O objeto conserva o código proprietário, mas
isola todos os símbolos globais com ac6blob_. Não é um módulo carregável.
Não chamar os entrypoints Linux antigos: eles ainda usam o ABI 2.6.36.

## Verificação
python3 tests/test_stock_boundary.py

Os testes precisam do blob privado e de binutils-arm-linux-gnueabi.

## Plataforma antes do Wi-Fi
Ver docs/PLATFORM.md. O suporte novo está em platform/.
Aplicação em checkout pristine: python3 tools/apply_platform.py upstream
Configuração: make -C upstream defconfig
Build: workflow .github/workflows/build-clean-platform.yml no repositório privado.
Compilar somente no GHA; tools/build_platform.sh recusa execução local.
Estado e logs: reports/platform-build/{stage,build.log,exit-code}.
Ausência de exit-code significa que o processo ainda não registrou conclusão;
confira também o PID, não presuma atividade apenas pela ausência do arquivo.
