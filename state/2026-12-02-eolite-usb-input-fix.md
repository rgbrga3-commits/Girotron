# Girotron MINIX — estado da correção Eolita/USB

Data: 2026-12-02 (UTC-03:00)
Branch: `eolite-usb-input-fix-20261202`

## Correções incluídas no estado local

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

## Arquivos salvos nesta branch

- `minix/drivers/usb/usbd/base/i386/usbd_i386.c`: fonte completa da política USB segura.
- `state/patches/girotron-desktop-eolite.patch`: diff focado para paginação do Goto e preservação do erro de montagem.
- `state/patches/eolite-contract-tests.patch`: alterações aos contratos de USB/Eolita.

A branch foi criada a partir de `main` e os arquivos acima foram enviados diretamente pelas ferramentas GitHub, sem exigir WSL. O repositório original tinha apenas `README.md` e `LICENSE`; portanto, as alterações do desktop e dos testes são guardadas como patches focados, não como uma árvore completa/compilável do MINIX. A importação completa de fontes não foi feita.

A imagem uiW permanece local, fora do GitHub. Nome: `_tools/downloads/girotron-15b-uiW-eolite-safe-xhci-20261202.img`; SHA-256: `cea038ec0ad588c54091334dee080d1f2783e0ff37d3e6cc3399be6aab8931f6`. O upload da imagem não foi tentado porque este fluxo não aceita o binário de 185,6 MB. Ainda não houve validação no hardware físico.
