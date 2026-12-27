# Comandos personalizados do GiroTron

Este documento lista **todos os comandos que existem por causa do projecto
GiroTron** (não vêm no MINIX 3.3.0), onde correm, o que fazem e que ficheiros
escrevem em `/var/run`.

O GiroTron tem **três** sítios onde se escrevem comandos:

1. **Console do Eolita** (janela «Eolita (Ficheiros)», linha de comando + linha
   de parâmetros) — `minix/commands/girotron/girotron_desktop.c`.
2. **Shell** (app «Shell» do dock) — o mesmo `girotron_desktop.c`, com
   *builtins* próprios.
3. **Consola GiroTron** (`/usr/bin/girotron`, fora do desktop) — comandos de
   linha de comando (`minix/commands/girotron/girotron.c`).

---

## 1. Console do Eolita

A linha de cima é o **comando**, a de baixo são os **parâmetros**. O comando é
reconhecido por `console_tool_recognise()`; se não for um dos embutidos, é
lançado como programa externo (filho) e a saída vai para o ficheiro do slot —
o ciclo da interface nunca espera pelo filho.

| Comando | Parâmetros | O que faz | Estado / saída |
|---|---|---|---|
| `ping` | `<url\|ip> [espera-em-segundos]` | Ping **ICMP próprio** (`tool_ping`), sem `ping` do sistema: aceita `10.0.2.2`, `http://10.0.2.2/`, `8.8.8.8`. Mostra 4 tentativas, tempo mínimo/máximo/médio e o estado da rede. | resumo na janela e no clipboard (`msx_file_write("Ping", …)`); lê `/var/run/girotron-net.status` |
| `corrigir` / `scandisk` | `<unidade>` (ou vazio = lista) | Verifica a FAT/NTFS do volume (`tool_scan`), grava o estado antes/depois, diz se está «SUJO» ou «limpo». | resumo em `msx_file_write("Corrigir", …)` |
| `formate` / `format` | `<unidade> [fat32\|fat16\|fat12]` | **Formatação rápida FAT** (`gfat_format`): BPB, FSInfo (+cópia), duas FATs e raiz; não varre a área de dados. NTFS não (diz que exige o Windows). | resumo na janela |
| `inet` / `rede` | — | Pede a rede ao `/etc/girotron-netinit` (`tool_inet` → `net_activate()` com `GIROTRON_NET_REQUEST=1`). | `/var/run/girotron-net.status` (`A-LIGAR …` → `CONFIGURADO …`), log em `/var/run/girotron-net.log` |
| `senha` | `<nova>` \| `limpar` | Grava/apaga o registo de senha de arranque no **LBA 2** (SHA-256). O eco nunca mostra a senha. | regrava o LBA 2 do disco fixo (3..8/USB como alternativa) |
| `pkgin` | `update\|list\|search\|install\|remove\|installed` | Gestor de pacotes (HTTP + INFLATE + tar próprios). Sem `pkgin` externo na imagem usa o **embutido** (`gpkgin_main`). | imprime no console; instala em `/usr/pkg` |
| `sonda` | — | Lança `/usr/bin/sonda` (binário independente) e mostra o relatório. | relatório completo em `/var/run/girotron-clipboard.txt`; **F11** no Eolita grava `sonda.md` |
| `eolita` / `explorador` | `<pasta>` (opcional) | Abre o explorador nessa pasta (por omissão `/`). | janela do Eolita |
| `start` / `run` / `shell` | `<programa> [parâmetros]` | Lança qualquer binário do sistema (`shell_prog_exists`) como filho directo. | `[start <prog> pid N]` |
| `clear` / `cls` | — | Limpa a janela do console. | — |
| `ls` / `dir` | `[pasta]` | Lista ficheiros (o `dir` usa o formato largo). | janela do console |
| `reboot` / `sair` | — | Reset forçado (`desktop_reboot(RB_AUTOBOOT)`): `service down` em fundo, SIGKILL, `sync`, `/sbin/reboot`. | — |

Comandos externos conhecidos que o console aceita directamente (lista
`known[]`): `ls`, `cat`, `ps`, `dir`, `sh`, `echo`, `kill`, `df`, `netstat`,
`ping`, `sonda`, `inet`, `rede`, `pkgin`, `girotron_pkgin`, `date`, `id`,
`whoami`, `hostname`, `pwd`, `cd`, `mkdir`, `rmdir`, `rm`, `cp`, `mv`, `grep`,
`head`, `tail`, `wc`, `sleep`, `uname`, `mount`, `umount`, `reboot`,
`poweroff`, `halt`, `sync`, `clear`, `env`, `vi`, `edit`, `more`, `less`.

## 2. Shell (app do dock)

O Shell é uma janela com PTY próprio e *builtins* que correm **dentro** do
desktop (sem `fork`):

| Comando | O que faz |
|---|---|
| `clear` / `cls` | Limpa o ecrã do Shell. |
| `ls` / `dir` | Lista o directório actual (o `dir` em formato largo). |
| `inet` / `rede` | `net_activate()` e resposta imediata: `Rede: pedido enviado (a ligar em fundo)`, caminho do estado e do log, e a legenda dos ícones (cinza/amarelo/verde/vermelho). |
| `senha <nova>` \| `senha limpar` | Igual ao console (LBA 2), com o eco `$ senha ******`. |
| `start` / `run` / `shell <prog> [params]` | Lança um binário externo. |
| `reboot` / `sair` | Reset forçado. |
| `pkgin …` | Corre o gestor de pacotes e mostra a saída no Shell. |

Qualquer outro nome só é aceite se existir como programa
(`shell_prog_exists`) ou estiver na lista `known[]`; caso contrário responde
`nao conheco o comando: <nome>` e sugere `start/run/shell <programa>`.

## 3. Consola GiroTron (`/usr/bin/girotron`)

Sem interface gráfica (build de host ou MINIX). Comandos:

`scan` (indexa a pasta `documentos`), `search <texto>` (busca aproximada no
índice HDC), `run <texto>` (executa um guião TinyPy), `list` (lista o índice),
`status` (estado do índice/serviço), `help`, `exit`.

No build MINIX, `learn <texto>`, `recall` e `memstatus` falam com o serviço
HDC (`/service/girotron`) pelo endpoint
`/var/run/girotron-hdc.endpoint` (blocos de 40 bytes).

## 4. Utilitários com linha de comando própria

### `/usr/bin/pkgin` (e `girotron_pkgin`)

```
pkgin — gestor de pacotes do GiroTron (http, sem TLS)
  pkgin update              descarrega o indice do repositorio
  pkgin list [texto]        lista (ou filtra) os pacotes
  pkgin search <texto>      procura no nome
  pkgin install <nome>      descarrega e instala em /usr/pkg
  pkgin remove <nome>       apaga o que o pacote instalou
  pkgin installed           o que esta instalado
Configuracao: /etc/pkgin.conf (repositorio http://...)
```

A rede tem de estar ligada (`inet`/`rede`) antes de `update`/`install`.

### `/usr/bin/minixai`

`minixai simd` (testa os kernels AVX/escalares), `minixai selftest`
(prova numérica do motor Mamba), `minixai bench`, `minixai train`
(treino, incluindo distribuído com `ai_netd`), `minixai kernel-test`
(prova da chamada ao sistema `SYS_AI`).

### `/usr/bin/girotron_llm`

`serve` / `daemon` (serviço de inferência), `ask <texto>` (cliente),
`status` (estado do serviço). FIFOs: `/var/run/girotron-llm-req` e
`/var/run/girotron-llm-resp`.

### `/usr/bin/player`

Leitor de áudio WAV: toca por `/dev/audio`, volume por `/dev/mixer`. O desktop
escreve comandos num FIFO e lê `/var/run/girotron-som.status`.

### `/usr/bin/sonda`

Sem argumentos. Só lê `/var/run` e escreve o relatório (ver
[`SONDA.md`](SONDA.md)).

### `/etc/girotron-netinit`

Não é um comando de consola: é o script de arranque da rede, invocado pelo
desktop com `GIROTRON_NET_REQUEST=1` (ou por um ensaio com
`GIROTRON_NET_TEST=1`). Ver [`REDE-E-INTERNET.md`](REDE-E-INTERNET.md).

## 5. Ficheiros de estado em `/var/run` (o que cada comando escreve)

| Ficheiro | Escrito por | Conteúdo |
|---|---|---|
| `girotron-net.status` | `girotron-netinit` | `A-LIGAR <passo>`, `CONFIGURADO driver=… ip=… internet=…`, `SEM-DRIVER`, `SEM-IP`, `DESATIVADA` |
| `girotron-net.log` | `girotron-netinit` | Diário completo da activação |
| `girotron-net.pid`, `girotron-net.lock/` | `girotron-netinit` | PID e tranca (`mkdir` atómico) |
| `girotron-netcfg` | modal «CONFIGURAR INTERNET» | `MODO=dhcp\|estatico`, `IP=`, `MASCARA=`, `GATEWAY=` |
| `girotron-clipboard.txt` | `/usr/bin/sonda` | Relatório da sonda (o F11 grava `sonda.md`) |
| `girotron-som.status`, `girotron-som.volume` | desktop/player | Estado e volume do som |
| `girotron-dock-usage` | desktop | Contagem de uso por aplicação (ordem do dock) |
| `girotron-boot.log` | `girotron_bootlog` + vigia | Registo de arranque e batimentos do ciclo |
| `girotron-hdc.endpoint` | `/service/girotron` | Endpoint IPC do serviço de memória |
| `girotron-llm-req` / `girotron-llm-resp` | `girotron_llm` | FIFOs do serviço de IA |
| `girotron-usb.request` | desktop | FIFO de pedidos USB (**nunca** aberto pela sonda) |
| `girotron.desktop.ready` | desktop | Marcador de interface pronta |
| `girotron-<driver>.log` | `girotron-netinit` | Rasto do driver candidato (`anunciado`, `probe: visivel …`) |
| `girotron-net-pci.log` | `girotron-netinit` | Rasto do PCI (ACL dos drivers) |

