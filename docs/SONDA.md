# A sonda do GiroTron

`/usr/bin/sonda` (fonte: `minix/commands/girotron_sonda/sonda.c`) é o
**relatório de diagnóstico do sistema**. É lançada pelo console do Eolita com
o comando `sonda`, ou à mão (`sonda`), e é **só leitura de `/var/run`**.

## Porquê «só leitura de `/var/run`»

As versões antigas da sonda abriam os nós de bloco em `O_RDWR`, mandavam
`DIOCFLUSH`, montavam `gntfs`/`gfat`, liam o `$Bitmap`/FAT inteiro em pedidos
de 4 kB e escreviam um espaço em `/dev/tty00`. Resultado: o HD ficava a ler e a
gravar e, como o **VFS serve um pedido de cada vez**, o ciclo da interface
esperava pelo disco — a interface caía para 1 iteração/s.

A sonda de 2026-12-17 em diante **não abre dispositivos, não monta volumes, não
lança processos nem filhos, não espera (`sleep`/`alarm`) e não fala com serviço
nenhum**. Copia os ficheiros que o arranque, os serviços, os controladores e o
próprio desktop já gravaram em `/var/run` (RAM) e escreve o relatório no
clipboard.

## O que lê

Três tabelas fixas (nada é descoberto com `opendir` — `opendir` não entra no
ciclo do desktop):

### 1. Estados dos serviços (`sonda_statuses[]`)

| Nome | Ficheiro |
|---|---|
| `pci` | `/var/run/girotron-pci.status` |
| `at_wini` | `/var/run/girotron-at-wini.status` |
| `hdc-boot` | `/var/run/girotron-hdc-boot.status` |
| `hdc` | `/var/run/girotron-hdc.status` |
| `usb` | `/var/run/girotron-usb.status` |
| `devmand` | `/var/run/girotron-devmand.status` |
| `input` | `/var/run/girotron-input.status` |
| `pckbd` | `/var/run/girotron-pckbd.status` |
| `hdaudio` | `/var/run/girotron-hdaudio.status` |
| `som` | `/var/run/girotron-som.status` |
| `net` | `/var/run/girotron-net.status` |
| `ia` | `/var/run/girotron-ai-kernel-test.status` |

Cada linha sai com o estado, a idade (`ha 6m24s`) e a coluna compacta
(`ativo`, `aguardando`, `timeout`, `off`, `erro N`) — a mesma tradução que a
barra do desktop usa.

### 2. Marcadores e PID do arranque (`sonda_markers[]`, só `stat()`)

`/var/run/devmand.pid`, `girotron-usbd.started`, `girotron-usbd.ready`,
`girotron.desktop.ready`, `girotron-usb.request`, `girotron-pci.lock`,
`girotron-hdc-formatted`, `girotron-som.volume`.

Nada de `kill(pid, 0)`: a sonda não toca em processos. O FIFO
`/var/run/girotron-usb.request` **nunca** é aberto (um `open()` ali bloqueava a
interface — diagnóstico de 2026-11-23): o ficheiro é classificado com `stat()`
e só os ficheiros **regulares** são abertos.

### 3. Registos (`sonda_logs[]`, copiados **pelo fim**)

| Secção | Ficheiro | Tecto |
|---|---|---|
| Registo de arranque | `girotron-boot.log` | 8192 B |
| Gerenciador de Status | `girotron-status.log` | 6144 B |
| Gerenciador de Status (anterior) | `girotron-status.log.1` | 4096 B |
| Controladores USB / USBD | `girotron-hdc.log` | 6144 B |
| Erros do rc | `girotron-rc-errors.log` | 3072 B |
| Servidor PCI | `girotron-pci-init.log` | 2048 B |
| Devmand / USB | `devmand-debug.log` | 3072 B |
| Entrada USB HID | `girotron-usb-hid.log` | 2048 B |
| Rede | `girotron-net.log` | 1536 B |
| Entrada | `girotron-input.log` | 1536 B |
| Desktop | `girotron-desktop.log` | 1536 B |
| Vigia do ciclo | `girotron-cpu.status` | 1536 B |
| Arranque gráfico | `girotron-vga-ui.log` | 1024 B |
| Verificação FAT | `girotron-fat-verify.log` | 1024 B |
| URB stats | `girotron-urbstats` | 256 B |
| Sonda do terminal | `girotron-bootlog-probe.log` | 768 B |
| Escrita no terminal | `girotron-bootlog-write.log` | 768 B |
| IA (arranque / serviço / autoteste) | `girotron-ai-*.log` | 768 B cada |
| AVX | `girotron-avx-test.log` | 768 B |
| Escrita USB | `girotron-usb-write-error.log` | 768 B |

Tecto do relatório inteiro: **32 768 bytes** (`SONDA_REPORT_MAX`), com 512 B
de reserva para as linhas de fecho. Quando o relatório não cabe, a sonda
corta numa linha inteira e diz quanto ficou de fora.

## Onde fica o relatório

```
/var/run/girotron-clipboard.txt      (escrito em girotron-clipboard.tmp + rename)
```

O **F11** no Eolita grava esse clipboard como `sonda.md` no volume de destino
(pendrive/HD), que é o ficheiro que o operador traz para o PC. O relatório é
escrito primeiro no temporário e só depois renomeado: o F11 nunca lê metade.

## Exemplo real (HP EliteDesk 705 G1, 27-12-2026 11:22:39)

Ficheiro completo: [`LOGS/sonda-hp-2026-12-27.md`](LOGS/sonda-hp-2026-12-27.md).

```
SONDA GIROTRON  Sun Dec 27 11:22:39 2026
== leitura dos registos de /var/run (so' leitura) ==
  a sonda nao abre dispositivos, nao lanca processos, nao espera
  nada e nao altera o sistema: copia os registos que o arranque, os
  servicos e o Gerenciador de Status ja' gravaram em /var/run (RAM).
  relatorio completo em /var/run/girotron-clipboard.txt
  o F11 no Eolita escreve-o em sonda.md
  barra de estado : PCI:ativo | AT_WINI:ativo (ahci)

== ESTADOS DOS SERVICOS (.status em /var/run) ==
  pci       ativo       girotron-pci.status          ha 6m24s
  at_wini   ativo (ahci) girotron-at-wini.status      ha 6m26s
  hdc-boot  indisponivel girotron-hdc-boot.status     ha 6m26s [indisponivel (worker exit 239)]
  usb       usbd ativo  girotron-usb.status          ha 6m23s
  devmand   EXECUTANDO pid=62 girotron-devmand.status      ha 6m31s
  input     ativo (kbdmux+mousemux) girotron-input.status        ha 6m28s
  som       off         girotron-som.status          ha 6m20s [desativado (a pedido: icone de som)]
  net       SEM-DRIVER (ver /var/run/girotron-net-pci.log) girotron-net.status          ha 3m56s
```

## Como interpretar (o que é cosmético e o que não é)

| Linha da sonda | Leitura correcta |
|---|---|
| `hdc-boot indisponivel (worker exit 239)`, `hdc ausente` | **Cosmético**: o serviço de persistência não arranca no boot, por desenho. |
| `usb usbd ativo` + `urb stats submits=512 ok=512 err=0` | O USB funciona. |
| `som off [desativado (a pedido: icone de som)]` | Normal: o som só arranca a pedido, depois de as partições estarem montadas. |
| `net SEM-DRIVER (ver /var/run/girotron-net-pci.log)` | Nenhum driver de rede aceitou a placa; ver o log do PCI e o `diagnostico VFS` no `girotron-net.log`. |
| `desktop loop: iter=… tick50=…` a subir a ~20/s | O ciclo da interface está vivo. |
| `vigia: iter/s=20 loop_max=666 draw_max=100` | Nenhuma iteração bloqueou mais de ~0,7 s. |
| `IA off [desativado (falta /etc/girotron-ai-kernel-test)]` | O autoteste de IA não está ligado nesta imagem. |

## Regras que a sonda respeita

* **Nunca** abrir dispositivos nem FIFOs; **nunca** `opendir`; **nunca** `kill`.
* **Nunca** bloquear o ciclo do desktop: corre num filho, e o pai só lê o
  ficheiro de saída quando o filho acaba (`waitpid(WNOHANG)`).
* **Nunca** alterar o sistema: só lê `/var/run` e escreve o clipboard.

