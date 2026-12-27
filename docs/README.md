# Documentação do GiroTron (índice)

Documentos escritos para este repositório. O `README.md` da raiz é a porta de
entrada (recursos, montagem, QEMU, comandos).

| Documento | O que explica |
|---|---|
| [`COMANDOS-PERSONALIZADOS.md`](COMANDOS-PERSONALIZADOS.md) | Todos os comandos do GiroTron: console do Eolita, Shell, consola `girotron`, `pkgin`, `minixai`, `girotron_llm`, `player`, `sonda`; e os ficheiros de estado em `/var/run`. |
| [`SONDA.md`](SONDA.md) | A sonda `/usr/bin/sonda`: porquê só leitura de `/var/run`, as três tabelas fixas, tectos, onde fica o relatório, como interpretar cada linha, exemplo real. |
| [`REDE-E-INTERNET.md`](REDE-E-INTERNET.md) | `girotron-netinit`: política «só a pedido», os 5 drivers, verificação dupla, estados, DHCP/estático, o EINVAL do VFS, o ensaio S61 e o que esperar no HP. |
| [`COMPONENTES-MINIX.md`](COMPONENTES-MINIX.md) | Mapa de ficheiros do que é nosso: comandos, drivers, servidores, bibliotecas, cabeçalhos, releasetools e as 203 famílias de patches. |
| [`MONTAGEM-DAS-IMAGENS.md`](MONTAGEM-DAS-IMAGENS.md) | Anatomia da imagem S61, `BOOT.CFG` real, cadeia de montagem, utilitários de imagem, regras e hashes das entregas. |
| [`QEMU-HP-ELITEDESK-705-G1.md`](QEMU-HP-ELITEDESK-705-G1.md) | Perfil QEMU do HP, o que o QEMU não emula, como repetir o ensaio de rede. |
| [`HISTORICO-DE-SESSOES.md`](HISTORICO-DE-SESSOES.md) | Linha do tempo: antes da rede, S44–S61 e onde está cada prova. |
| [`LOGS/`](LOGS/) | Sonda e logs reais do HP (2026-12-27) e o que provaram. |
| [`HISTORICO-README-ANTERIOR.md`](HISTORICO-README-ANTERIOR.md) | O README antigo (61 kB) preservado tal como estava. |
