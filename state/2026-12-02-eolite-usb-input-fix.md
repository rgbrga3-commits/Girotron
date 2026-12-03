# Girotron MINIX — estado da correção Eolita/USB

Data: 2026-12-02 (UTC-03:00)
Branch: `eolite-usb-input-fix-20261202`

## Correções locais

- Modo USB `auto` inicializa apenas xHCI. EHCI/UHCI/OHCI ficam com o BIOS para preservar a emulação PS/2; legado requer opt-in (`girotron_usb_legacy=1`) ou seleção explícita.
- Eolita: Goto com paginação UP/DN para todas as fontes; `G:` reposiciona a lista.
- Quando FAT e NTFS falham ao montar, o refresh deixa de tentar listar o volume desmontado e preserva o caminho do dispositivo e os dois códigos de erro. A mensagem inicial já não substitui o diagnóstico.
- Atualizados os testes de contrato, verificador da imagem e documentação local.

## Validações concluídas

- `_tools/tests/test_girotron_sonda.py`: 34 testes OK.
- `_tools/tests/test_girotron_uiG_regressions.py` no WSL: 4 testes OK.
- `_tools/tests/test_replace_girotron_ramroot.py`: 6 testes OK.
- `_tools/Verify-GiroTron-Final-Image.sh`: `VERIFICACAO: OK`.
- Build da imagem uiW concluído, 185597952 bytes; `BOOT.CFG` preservado byte a byte em relação à uiV.
- SHA-256 da uiW: `cea038ec0ad588c54091334dee080d1f2783e0ff37d3e6cc3399be6aab8931f6`.
- SHA-256 do `BOOT.CFG` (uiV e uiW): `3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`.

## Estado de publicação

Este repositório tinha apenas `README.md` e `LICENSE` na branch `main`; não continha a árvore de fontes `girotron-minix`. A pasta local também não é um checkout Git, e não há credencial Git de linha de comando configurada nesta sessão. Por isso, esta branch contém este registro de estado, mas **ainda não contém a importação das fontes nem o patch executável**.

A árvore `_tools` local contém cerca de 8,45 GB, majoritariamente imagens/resultados e artefatos gerados, e deve ser filtrada antes de uma importação de fontes. A imagem uiW permanece local, fora do GitHub; não foi incluída como binário. Ainda não houve validação no hardware físico.

Imagem local: `_tools/downloads/girotron-15b-uiW-eolite-safe-xhci-20261202.img`.
