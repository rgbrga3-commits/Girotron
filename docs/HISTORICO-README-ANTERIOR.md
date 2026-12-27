# GiroTron para MINIX 3 — desktop experimental

Este é um protótipo de espaço de usuário para MINIX 3.3, não um sistema
operacional completo. O desktop usa framebuffer VBE; os recursos e limites
efetivamente verificados estão em [limites.md](./limites.md).

## Base canônica única para futuras modificações

A única imagem de referência é
[`girotron-15b-hid-proof-ohci-interrupt-idle-v1.img`](./_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img)
(295.698.432 bytes; SHA-256
`5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`).
O inventário completo da imagem, módulos, BOOT.CFG, proveniência disponível,
patches e lacunas de evidência está em
[`inventario-base-hid-proof.md`](./inventario-base-hid-proof.md). Os builders
ativos validam o SHA-256 dessa base e não aceitam outra imagem como fonte do
BOOT.CFG.

O usuário confirmou que esta imagem funciona. O teste automatizado registrado
para ela terminou com `visible_boot_test=FAIL` por não detectar marcadores de
boot/desktop; consulte o inventário antes de usar esse relatório como prova
visual. O manifesto registra somente SMP: não comprova PAE/AVX ou operação em
hardware físico. R46, v13, v4 e demais imagens continuam apenas como histórico;
não são bases alternativas.

Separadamente, a imagem
[`girotron-15b-uiW-smp-final-4cpu.img`](./_tools/downloads/girotron-15b-uiW-smp-final-4cpu.img)
é um registro histórico de teste SMP, não a referência canônica atual. Ela
mostrou o desktop 1280×800 no QEMU com quatro CPUs após 74 s; hash SHA-256
`9770e0b8816e310319fa3039c93a1524e164a2503539d7d17c9ad457a76f8bf3`.
Esse resultado não aprova PAE/AVX nem comprova funcionamento em hardware físico.
O manifesto, a captura e os logs estão em [limites.md](./limites.md).

### Documentação e linhagem

- [pae.md](./pae.md): arquitetura, fluxo de paging, mapeamento fisico e
  diagnosticos PAE.
- [avx.md](./avx.md): habilitacao XSAVE/AVX no kernel, despacho MINIXAI e
  listagens de codigo.
- [limites.md](./limites.md): estado atual, limites técnicos e regras para não
  misturar módulos de imagens antigas.
- [PROCEDIMENTO-GERAL.md](./PROCEDIMENTO-GERAL.md): procedimento e requisitos
  de evidência.
- [MINIXAI.md](./MINIXAI.md): subsistema SYS_AI/MINIXAI e testes.
- [marcos.md](./marcos.md): imagens e resultados em ordem cronológica.
- [CONTINUAR-PROJETO.md](./CONTINUAR-PROJETO.md): diário histórico; entradas
  antigas não são prova da R46.
- [CAMINHO-DAS-PEDRAS-PENDRIVE.md](./CAMINHO-DAS-PEDRAS-PENDRIVE.md): roteiro
  geral do projeto.
- [EOLITA-FAT-NTFS.md](./EOLITA-FAT-NTFS.md) e
  [AHCI-E-EOLITA.md](./AHCI-E-EOLITA.md): notas de implementação e validações
  históricas; consulte `limites.md` para o estado na R46.
- [PRINCIPIO-DA-INTERFACE.md](./PRINCIPIO-DA-INTERFACE.md): contrato da
  interface, não prova de funcionamento de input USB na R46.

Imagens e relatórios anteriores permanecem abaixo como arquivo histórico. Não
reutilize seus módulos binários; siga a regra da base única descrita no
[inventário](./inventario-base-hid-proof.md).

### Histórico — validação SMP/SYS_AI v38 (não usar como base)

A documentação anterior registra a imagem v38
`girotron-15b-uiW-smp-ai-preempt-handoff-v38.img` (SHA-256
`5db5578f8a2c125760d3e3ab46fac77e24c3f11f1be412e6047d78450f9aa5a7`) e seus
testes de SMP no QEMU. O arquivo da imagem não está presente em
`_tools/downloads/`; permanecem relatórios/capturas históricos em
`_tools/test-results/girotron-v38-*`. R46 substitui esse estado para a linha
atual; os arquivos v38 não são entrada nem fonte de módulos binários.

### Histórico — imagem final USB de 2026-11-19 (não é a base atual):

A imagem abaixo foi reconstruída da referência 15b e passou pelo teste QEMU com o
[`girotron-15b-hdc-usb-raw-final-20261119-xhci-polling.img`](./_tools/downloads/girotron-15b-hdc-usb-raw-final-20261119-xhci-polling.img),
Build ID `20261119-8fc5a299`, 293.601.280 bytes, SHA-256
`3f5ebb08ee8b9725c9eee9c71106c55de41933198b4c7e646b2a2f3241c1b3a2`.
A referência 15b abaixo permanece preservada.

O xHCI não depende mais de IRQ PIC legado nem de MSI/MSI-X: o worker existente
pesquisa o anel de eventos e as portas a cada 10 ms. O HDC cru fica na
partição 0xDA (64 MiB), inicialmente sem formato. O log fica isolado na
partição 0xDB (8 MiB); após enumerar o USB, o sistema valida o tipo e o
marcador dessa partição e grava dois slots alternados com geração, CRC e
leitura de retorno. Isso não exige formatar 0xDA e não grava nessa região.

Nos testes QEMU desta imagem, com 1 e 4 CPUs, PCI, `at_wini`, USB e HDC ficaram ativos; o log
serial registra `RAW_OPEN_OK` em `/dev/usb_disk2`, `BOOTLOG: WRITE_OK` e
`boot log read-back verified`. O log extraído da cópia de teste tem geração 2.
O hash SHA-256 da partição crua 0xDA foi idêntico antes/depois; nenhuma
formatação foi solicitada. Evidências:
[`serial QEMU SMP1`](./_tools/test-results/girotron-15b-xhci-polling-final-qemu.serial.log),
[`serial QEMU SMP4`](./_tools/test-results/girotron-15b-xhci-polling-final-smp4-qemu.serial.log),
[`log extraído`](./_tools/test-results/girotron-15b-xhci-polling-final-qemu.boot.log)
e
[`cópia QEMU gravável`](./_tools/test-results/girotron-15b-hdc-usb-raw-final-20261119-xhci-polling-qemu.img).

Este resultado comprova o caminho em QEMU, não um boot no computador físico.
Os logs de runtime usam o driver USB do MINIX após enumeração; não há gravação
por INT 13h da BIOS depois da entrada no kernel. Após a confirmação de escrita,
o serial ainda mostra `USB boot-log worker exited (239)`, ocorrência também
presente em logs QEMU anteriores; ela não impediu `WRITE_OK` nem a leitura de
retorno, mas sua origem permanece sem correção.
O launcher
[`Testar-GiroTron-QEMU.bat`](./_tools/downloads/Testar-GiroTron-QEMU.bat)
cria/reutiliza uma cópia separada para que os testes não alterem a imagem
final. Para reiniciar o teste do zero, remova somente essa cópia em
`_tools/test-results/`.

Depois de desligar o QEMU ou ejetar o pendrive com segurança, extraia o log
USB sem montar a mídia:

```powershell
python .\_tools\girotron_bootlog.py --image .\_tools\test-results\girotron-15b-hdc-usb-raw-final-20261119-xhci-polling-qemu.img --output .\girotron-boot.log
python .\_tools\girotron_bootlog.py --physical-drive N --output .\girotron-boot.log
```

Os boots QEMU xHCI da imagem anterior com 1 e 4 CPUs estão registrados em
[`girotron-15b-usb-trace-xhci-smp1-20261119.serial.log`](./_tools/test-results/girotron-15b-usb-trace-xhci-smp1-20261119.serial.log),
[`girotron-15b-usb-trace-xhci-smp1-20261119.stderr.log`](./_tools/test-results/girotron-15b-usb-trace-xhci-smp1-20261119.stderr.log),
[`girotron-15b-usb-trace-xhci-smp4-20261119.serial.log`](./_tools/test-results/girotron-15b-usb-trace-xhci-smp4-20261119.serial.log)
e
[`girotron-15b-usb-trace-xhci-smp4-20261119.stderr.log`](./_tools/test-results/girotron-15b-usb-trace-xhci-smp4-20261119.stderr.log).
Naquela imagem, PCI, `at_wini` e HDC saíram com código 0 e `RAW_OPEN_OK`
confirmou a região 0xDA; isso não substitui a validação desta imagem nem do
hardware físico.

O teste anterior de persistência e reboot após formatar está registrado em
[`girotron-15b-format-gate-first.serial.log`](./_tools/test-results/girotron-15b-format-gate-first.serial.log)
e
[`girotron-15b-format-gate-reboot.serial.log`](./_tools/test-results/girotron-15b-format-gate-reboot.serial.log).
O log extraído após aquele reboot está em
[`girotron-15b-format-gate-after-reboot.log`](./_tools/test-results/girotron-15b-format-gate-after-reboot.log).
Os oito testes Python focados e as verificações de sintaxe shell passaram.

### Histórico — base de referência 15b preservada (não é a base atual)

A imagem exata solicitada é
[`girotron-imgrd-iovec-diagnostic-20261115b.img`](./_tools/test-results/girotron-imgrd-iovec-diagnostic-20261115b.img),
Build ID `20261115-7d2e505e`, tamanho 109.817.856 bytes, SHA-256
`b842e65a7008ba4d878b9a35aa2cce268d671a170386b88da8072c42bbf1837b`.
Ela não foi alterada. O teste de formatação foi feito somente em uma cópia
descartável da imagem final.

As seções seguintes preservam resultados de builds anteriores como histórico;
para o estado atual, use **Imagem atual — R46** e [limites.md](./limites.md).

### Registro anterior (supersedido) — desktop-first e HDC opt-in

A imagem anterior de 2026-11-14 foi substituída como candidata de teste: sua
rotina podia iniciar armazenamento antes da interface. A nova imagem é
[`girotron-hdc-desktop-first-optin-20261114.img`](./_tools/downloads/girotron-hdc-desktop-first-optin-20261114.img),
SHA-256 `31e673896988a8195c9b6f06cb50eb79c1023b095cebea68fb972b425f4909b8`.
O `boot.cfg` embutido mostra antes do VBE `Carregando GiroTron. Tela pode
ficar preta ate o desktop.` e `Tempo de carga estimado: ate 5 minutos.`. O
desktop também desenha e atualiza `at_wini: ... | HDC: ...` na faixa inferior.
No boot normal, o desktop é lançado primeiro em segundo plano; PCI/`at_wini`/
HDC só são iniciados depois da prontidão do desktop e mediante o opt-in
explícito do menu. Sem essa opção, `at_wini` e HDC permanecem desativados; os
valores de teste `/dev/c0d1` e `524288` não estão no `rc.local` empacotado nem
há dispositivo raw padrão no servidor. Os `service up` de PCI, `at_wini` e HDC
têm limite de 20 s; timeout grava `indisponivel (tempo esgotado)`.

Entradas do menu:

- `Iniciar GiroTron` — VBE, armazenamento desligado (padrão).
- `Modo seguro (sem at_wini/HDC)` — VBE, sem os serviços `at_wini` e HDC.
- `GiroTron - diagnostico VGA (sem VBE/armazenamento)` — console VGA, sem VBE
  e sem serviços de armazenamento.
- `GiroTron - HDC opt-in (/dev/c0d0; pode ser disco interno)` — inicia
  explicitamente o caminho HDC; use somente com o dispositivo pretendido.
- `Editar opcoes de boot`.

QEMU confirmou o marcador serial do desktop 1024x768 em três cenários: PC sem disco IDE
em 279,5 s; PC com disco de dados IDE unit 1 em 267,9 s; Q35 com AHCI e sem
controlador `piix3-ide` em 267,8 s. Nos três, HDC ficou desativado por padrão.
Com IDE, QMP confirmou a unidade 1 e o disco de dados raw sem snapshot. Verify
antes/depois mostrou setor 0 e regiões fora dos LBAs 2048–133119 intactos; o
SHA-256 do disco permaneceu
`fdbf22048842e063286b44c2e9235950cd6ffaa71fe94e8e92fc301a0aba9bcb`.
O verificador registra SHA-256 do arquivo e timestamp local, além dos hashes
das regiões antes e depois da partição.

Esse ensaio valida a subida do desktop e a ausência de alteração no disco com
HDC desligado; não exercita o caminho HDC opt-in, formatação ou recall após
reboot.

Logs: [sem IDE](./_tools/test-results/girotron-desktop-first-optin-no-ide-serial.log),
[IDE](./_tools/test-results/girotron-desktop-first-optin-with-ide-serial.log),
[Q35/AHCI](./_tools/test-results/girotron-desktop-first-optin-q35-ahci-serial.log),
[verify antes](./_tools/test-results/girotron-desktop-first-optin-verify-before.txt)
e [verify depois](./_tools/test-results/girotron-desktop-first-optin-verify-after.txt).
Esse resultado é somente QEMU. O usuário posteriormente reportou foto do HP;
esta execução não repetiu o boot físico nem inspecionou a foto.

### Histórico (2026-11-13): caminho de produto HDC — aceite QEMU concluído

O builder agora instala os headers e recompila o serviço HDC e o desktop antes
de montar cada imagem, evitando empacotar binários antigos do `destdir`.
`make test-hdc-region test-hdc-store-raw test-hdc-raw` passou.

A imagem de produto atual é
[`girotron-hdc-product-path-accessible-20261113.img`](./_tools/downloads/girotron-hdc-product-path-accessible-20261113.img),
SHA-256 `d32bed5ebcab87e5830d248a66f774eceefd9e6f7ae4221af8533348cc5245f6`.
O disco descartável de dados é
[`girotron-hdc-product-path-data-20261113.img`](./_tools/test-results/girotron-hdc-product-path-data-20261113.img),
SHA-256 inicial `c07b72573d644631de20691bbf8243ed2598adc4326eee30e6bc4a3a8374807f`.
QMP confirmou boot em overlay/snapshot e disco de dados raw sem snapshot como
`ide0`, unit 1 (`/dev/c0d1`). O `verify` antes do aceite confirmou setor 0 e
áreas externas intactos; a saída `No writes were observed in the 0xDA
partition` e exit 1 são esperados antes da formatação.

O desktop permite agora abrir apps pelo teclado (`Esc`, `Tab`, `Enter`) com
foco visível no dock; a janela Memória mantém o modo BUSCAR/APRENDER indicado
por texto. Os controles continuam desenhados diretamente no framebuffer e não
expõem nomes/roles a APIs de leitor de tela; essa limitação segue aberta.

O primeiro ciclo foi inconclusivo: após um reboot, a região estava pronta com
dois registros, mas a busca da frase esperada não encontrou memória. A
inspeção somente de leitura do journal revelou que os dois payloads eram
`fdfs`; a frase esperada não estava gravada. A falha não foi mascarada com
formatação.

No Boot 4, sem reformatar, o texto
`GiroTron HDC produto 2026-11-13` foi digitado na janela Memória, conferido
visualmente com o modo `APRENDER` antes de confirmar, e a interface mostrou
`TEXTO APRENDIDO REGISTROS: 3`. O verify após o aprendizado passou.

No Boot 5, com os mesmos arquivos e sem formatar, QMP confirmou boot em
snapshot e disco raw sem snapshot como IDE unit 1 (`/dev/c0d1`). O serial
confirma `at_wini instance 0 active`, leitura da MBR (`errno=0`), aviso de
geometria (524160 contra 524288 setores; diferença 128, menor que um cilindro
de 1008 setores) e serviço HDC ativo. Após reboot, DISK mostrou `REGIAO PRONTA`
e `REGISTROS: 3`; a janela Memória recuperou exatamente
`GiroTron HDC produto 2026-11-13`.

O verify depois do recall passou: setor 0 e tudo fora dos LBAs 2048–133119
permaneceram inalterados. O hash atual do disco de dados é
`fdbf22048842e063286b44c2e9235950cd6ffaa71fe94e8e92fc301a0aba9bcb`; o hash da
imagem de boot permanece `d32bed5ebcab87e5830d248a66f774eceefd9e6f7ae4221af8533348cc5245f6`.
O disco descartável contém três registros (dois `fdfs` do ciclo inicial e a
frase validada); não foi reformatado no ciclo final. Nenhuma gravação em
pendrive foi feita.

O primeiro boot da imagem anterior falhou porque `ps` dependia de `/proc/kinfo`;
foi encerrado sem escrita, verificado e não deve ser reutilizado. O hook foi
corrigido para iniciar `at_wini` diretamente pela invocação canônica do
serviço.

### Ordem de boot gráfico — 2026-11-14

A nova imagem
[`girotron-hdc-permanence-graphics-last-serial-20261114.img`](./_tools/downloads/girotron-hdc-permanence-graphics-last-serial-20261114.img),
SHA-256 `c715d76c2eec447403432c5e974db48ccf066d66c05dcc94f13ffcdaab647925`,
foi criada sem sobrescrever imagens anteriores. No boot normal, PCI, `at_wini`
e HDC iniciam antes de input, teclado, framebuffer e desktop. No modo sem IDE,
o HDC informa `errno=6` para o dispositivo ausente, mas o desktop fica pronto
em 1024x768 após 287,9 s. Com o disco persistente IDE unit 1, o desktop fica
pronto em 1024x768 após 273 s; o HDC lê a MBR (`errno=0`) e emite o aviso CHS
esperado (524160 contra 524288 setores, delta 128, cilindro de 1008).

QMP confirmou o boot em snapshot e o disco de dados raw sem snapshot como
`ide0-hd1`, `ide.0`, unit 1. O verify antes e depois confirmou setor 0 e áreas
fora dos LBAs 2048–133119 inalterados; o hash completo do disco permaneceu
`fdbf22048842e063286b44c2e9235950cd6ffaa71fe94e8e92fc301a0aba9bcb`. Não houve
formatação nem aprendizado nesta execução. Os logs seriais estão em
[`no IDE`](./_tools/test-results/girotron-permanence-graphics-last-serial-no-ide-serial.log)
e [`com IDE`](./_tools/test-results/girotron-permanence-graphics-last-serial-with-ide-serial.log).

Esse ciclo confirma a prontidão pelo serial em QEMU headless, não uma inspeção
visual nem recall manual nesta imagem. O aceite visual/recall anterior continua
referente à imagem de produto de 2026-11-13.

### Sonda HDC raw independente — Run 1 falhou antes de ler a MBR

A primeira imagem executou a sonda antes de `Starting services:`. O log
[`girotron-hdc-rawprobe-run1-serial.log`](./_tools/test-results/girotron-hdc-rawprobe-run1-serial.log)
registrou `RAW_TEST: ERROR stage=open-device errno=6 (Device not configured)`;
não houve `WRITE_OK`. O verificador confirmou
`No writes were observed in the 0xDA partition`.

A sonda agora roda após os serviços e scripts locais, somente na imagem de
teste. Ela tenta novamente por até 30 vezes, com intervalo de 1 segundo, e
**somente** quando recebe `ENXIO`; outros erros encerram a tentativa sem retry.
Cada chamada é registrada como tentativa e resultado, inclusive o errno
numérico e o estágio. O setor 0 é lido do nó inteiro `/dev/c0d1` com
`open("/dev/c0d1", O_RDONLY)` e leitura de 512 bytes no offset 0. O backend
valida assinatura, entradas e partição 0xDA antes de abrir o nó de partição ou
o disco para escrita; imprime `RAW_TEST: MBR_OK` com nó e geometria após
validar. A escrita no journal só começa depois dessa validação.
Se nenhum nó `/dev/c0d1p0`–`p3` existir, o backend abre `/dev/c0d1` para
escrita como fallback; a região raw traduz LBA relativo adicionando 2048 e
recusa qualquer acesso fora dos 131072 setores da partição. Se encontrar nó de
partição mas sua geometria não corresponder à MBR, aborta sem fallback.
O teste da região cobre: `n > nsectors` (inclusive `n = UINT32_MAX` com
`lba = 1`), `lba > nsectors - n` (incluindo cruzar/falhar além do fim) e o
relativo `-2048` convertido para `uint64_t`, que somado sem validação poderia
transbordar para o LBA 0. Todos precisam retornar `EINVAL` sem gravar nem
alterar a MBR.

A guarda de produção foi alterada depois da imagem
`girotron-hdc-rawprobe-30s-test.img` (hash `2252ed94…`): agora valida primeiro
`count > nsectors` e depois `lba > nsectors - count`, sem somar antes da
checagem. **Não use a imagem antiga.** A nova imagem com a guarda corrigida é
[`girotron-hdc-rawprobe-30s-bounds-test.img`](./_tools/downloads/girotron-hdc-rawprobe-30s-bounds-test.img),
SHA-256
`b501ba19671c352f4933a980f749df891cd387d2ff76b81d1fc8e1f0769535b1`.
`make test-hdc-region` passou (`girotron_hdc_region: ok`). O `verify`
pré-execução retornou `No writes were observed in the 0xDA partition` (exit 1
esperado antes da primeira gravação).

**Resultado do boot com a imagem corrigida:** foi observada uma VM QEMU já
ativa com a imagem corrigida em `snapshot=on` e o mesmo disco descartável em
`snapshot=off`; não foi iniciada uma segunda instância concorrente. A VM chegou
ao desktop e executou a sonda após os serviços. Todas as 31 aberturas de
`/dev/c0d1` em somente leitura falharam em `stage=open-disk-readonly` com
`errno=6 (ENXIO)`, incluindo 30 retries de 1 segundo. Portanto, a falha ocorre
antes de ler o setor 0: não há `MBR_OK`, `WRITE_OK` nem formatação. A execução
foi encerrada via QMP e o `verify` posterior retornou novamente
`No writes were observed in the 0xDA partition` (exit 1 esperado). Run 2 não
deve ser executado.

Log serial completo deste boot:
[`girotron-hdc-rawprobe-30s-run1-attempt2-serial.log`](./_tools/test-results/girotron-hdc-rawprobe-30s-run1-attempt2-serial.log).
O log combinado original permanece preservado em
[`girotron-hdc-ide-serial.log`](./_tools/test-results/girotron-hdc-ide-serial.log).
O hash SHA-256 da imagem executada é
`b501ba19671c352f4933a980f749df891cd387d2ff76b81d1fc8e1f0769535b1`.

### Diagnóstico de `at_wini` e teste IDE index=0

Não reexecutei a imagem acima. Imagens diagnósticas novas foram criadas, cada
uma com boot em snapshot e o disco descartável sem snapshot. O hook de teste
agora registra `stat`, `ps` e o resultado de iniciar PCI/`at_wini`; isso não
altera a configuração de inicialização do produto. Uma primeira tentativa de
iniciar `at_wini` sem PCI provocou `rs(2): panic:
pci_set_acl: ds_retrieve_label_endpt failed for 'pci': -3`; nas tentativas
seguintes o hook iniciou PCI antes de `at_wini`.

No teste corrigido com o disco em IDE index=1, `service up` de PCI e `at_wini`
retornou sucesso. `stat` confirmou `/dev/c0d1` como major 3, minor 5, mas
`open(O_RDONLY)` ainda falhou 31 vezes com `errno=6 (ENXIO)` em
`open-disk-readonly`. A listagem `ps` inicialmente falhou porque `/proc/kinfo`
não estava montado.

O código de `at_wini` inicializa slots de master e slave e tenta identificar a
unidade selecionada quando ela é aberta; não exige que o master esteja
presente para sondar o slave. Conforme a condição solicitada, foi então
testada uma imagem nova com o disco em IDE index=0 (`/dev/c0d0`) e o backend
sem fallback gravável para o disco inteiro. Naquela imagem, o backend ainda
podia procurar `p0`–`p3`. Com `procfs` montado, `ps` confirmou
`/service/at_wini` ativo (PID 139); `stat` mostrou `/dev/c0d0` major 3,
minor 0, e `ls` mostrou `/dev/c0d0p0` major 3, minor 1. Mesmo assim, o
`open(O_RDONLY)` de `/dev/c0d0` falhou 31 vezes com `ENXIO`, antes da leitura
da MBR.

Foi então construída e executada uma imagem diagnóstica separada que só pode
abrir `/dev/c0d0p0` para escrita, sem fallback para o disco inteiro nem busca
por `p1`–`p3`. O arquivo
[`girotron-hdc-rawprobe-c0d0-p0-only-final-run1-retry-serial.log`](./_tools/test-results/girotron-hdc-rawprobe-c0d0-p0-only-final-run1-retry-serial.log)
confirma PCI e `/service/at_wini` ativos, os nós `/dev/c0d0` (major 3, minor 0)
e `/dev/c0d0p0` (major 3, minor 1), e 31 falhas `errno=6 (ENXIO)` em
`open-disk-readonly`. A falha ocorreu antes de ler a MBR; portanto, o caminho
restrito de escrita em `p0` não chegou a ser exercitado. Não houve `MBR_OK`,
formatação ou escrita.

A imagem executada foi
[`girotron-hdc-rawprobe-c0d0-p0-only-final.img`](./_tools/downloads/girotron-hdc-rawprobe-c0d0-p0-only-final.img),
SHA-256 `026256df914e232b3c6800db6f493fd81c73a0be43a257595d39766355e98bd1`.
O `verify` antes e depois retornou `No writes were observed in the 0xDA
partition` (exit 1 esperado); o SHA-256 do disco de dados permaneceu
`c07b72573d644631de20691bbf8243ed2598adc4326eee30e6bc4a3a8374807f`.
Registros:
[`girotron-hdc-rawprobe-c0d0-p0-only-final-verify-before.txt`](./_tools/test-results/girotron-hdc-rawprobe-c0d0-p0-only-final-verify-before.txt),
[`girotron-hdc-rawprobe-c0d0-p0-only-final-run1-verify-after.txt`](./_tools/test-results/girotron-hdc-rawprobe-c0d0-p0-only-final-run1-verify-after.txt).
Run 2 não se aplica: não houve `WRITE_OK`.

Para as imagens diagnósticas anteriores ao teste de capacidade abaixo,
`verify` antes e depois reportou
`No writes were observed in the 0xDA partition` (exit 1 esperado quando não
houve gravação). Os hashes, logs seriais e verificações individuais estão
registrados em [`CONTINUAR-PROJETO.md`](./CONTINUAR-PROJETO.md).

#### Resultado do controle de `at_wini` com IDE index=0

Concluídos os itens de inspeção do driver, `service up`, `system.conf` e QMP,
foi executado o controle solicitado sem criar imagem nova. O mesmo boot image
foi conectado pelo USB para iniciar e também como `ide0-hd0`, com snapshot.
QMP confirmou `piix3-ide`, barramento `ide.0` e unidade `unit=0`. O hash do
boot image antes e depois permaneceu
`026256df914e232b3c6800db6f493fd81c73a0be43a257595d39766355e98bd1`.

O hook de teste iniciava `at_wini` com
`/bin/service up /service/at_wini -label at_wini`, sem `-dev`. Nesse estado, a
sonda registrou 31 falhas `errno=6 (ENXIO)` em `open-disk-readonly`. Após
encerrar esse serviço e iniciá-lo como no boot — com `-c`, `-dev /dev/c0d0` e
`-label at_wini_0` — uma leitura somente leitura de 16 bytes por
`/usr/bin/od -N 16 /dev/c0d0` imprimiu os bytes e retornou `OD_STATUS=0`.
Assim, a hipótese de falha geral do `at_wini` foi descartada; a diferença de
configuração do `service up` do hook é a causa confirmada para o `ENXIO`.
Como o controle aplicou `-c`, `-dev` e o label de boot juntos, não isolou qual
argumento individual é suficiente; a ausência de `-dev` é o desvio funcional
mais evidente. O disco de dados ainda precisa ser retestado com a invocação
corrigida; este controle não prova que aquele disco foi reconhecido.

O teste anterior com `head` também registrou
`MFS: block special safecopy failed (rw=0, error=-14)`; por isso seu status 0
isolado não foi tratado como leitura válida. A leitura de `od`, que imprimiu
dados, é a evidência positiva do controle. Não houve escrita, formatação,
execução de Run 2 ou criação de imagem nesta etapa. Os trechos e logs estão
em [`CONTINUAR-PROJETO.md`](./CONTINUAR-PROJETO.md).

#### Geometria CHS de `at_wini` e persistência HDC validada

O hook de teste agora usa exatamente a linha da instância 0 em
`ramdisk/rc` — `/bin/service -c up /service/at_wini -dev /dev/c0d0 -label at_wini_0`
— apenas quando não encontra o processo; não passa `pci_debug`. A sonda é
protegida por lockfile, executa uma leitura prévia de 512 bytes com `dd` e
outra com `pread`/buffer alinhado, e só então inicia seu fluxo. A leitura MBR
da sonda também usa `pread` e registra tamanho, offset, alinhamento e errno.
As cópias repetidas do log foram removidas. As duas linhas de boot repetidas
(`rc.local started` e `probe deferred`) vêm de `girotron_x86.rc`, que imprime
cada status em `/dev/console` e `/dev/tty00`, ambos encaminhados à serial.

#### Confirmação da geometria reportada

No `at_wini.c`, `w_identify` inicialmente calcula a capacidade por CHS:

```c
wn->cylinders = id_word(1);
wn->heads = id_word(3);
wn->sectors = id_word(6);
size = (u32_t) wn->cylinders * wn->heads * wn->sectors;
if ((w & ID_CAP_LBA) && size > 512L*1024*2) {
    size = id_longword(60);
    ...
}
wn->part[0].dv_size = (u64_t)size * SECTOR_SIZE;
```

`DIOCGETP` devolve `entry.size = dv->dv_size`; `w_geometry` preenche os
campos de geometria com cylinders, heads e sectors identificados pelo drive.
O QEMU `info qtree` informou **520 cilindros, 16 cabeças, 63 setores**:
`520 * 16 * 63 = 524160`. O ramo LBA do driver só substitui a capacidade
quando a capacidade CHS excede 1.048.576 setores; este disco de 524288 setores
fica abaixo desse limiar. Assim, a diferença de 128 setores é explicada pelo
CHS, sem alterar `at_wini`.

A checagem da sonda agora exige que a capacidade do driver alcance o fim da
partição e que a entrada MBR caiba tanto no tamanho do driver quanto no
tamanho conhecido do arquivo de teste. Uma diferença **menor que um cilindro**
(1008 setores) gera `WARN` com os dois tamanhos e a diferença; diferença de
um cilindro ou mais é recusada. Permanecem estritas as validações de tipo
único 0xDA, início LBA 2048, 131072 setores, sobreposição e limites.
`make test-hdc-region` passou nos casos de capacidade abaixo do fim da região
(recusa), diferença de 1007 setores (aviso), igualdade (ok) e diferença acima
de um cilindro em ambas as direções (recusa).

#### Run 1 e Run 2

A imagem nova
[`girotron-hdc-rawprobe-capacity-run1.img`](./_tools/downloads/girotron-hdc-rawprobe-capacity-run1.img)
tem SHA-256
`3e61e299e90ff89edad41d927f12bc251ba61d1be861887d13c0c027ca452989`.
O boot ficou em snapshot; o mesmo disco descartável permaneceu sem snapshot,
anexado como `ide0-hd1` / IDE unit 1 / `/dev/c0d1` (major 3, minor 5).
`/dev/c0d1p0` foi major 3, minor 6.

Run 1 registrou `MBR_OK` para LBA 2048 e 131072 setores, seguido de
`WARN geometry driver_sectors=524160 image_sectors=524288 difference=128
cylinder_sectors=1008` e **`WRITE_OK count=1`**. O setor 0 e todas as áreas
fora dos LBAs 2048–133119 permaneceram idênticos ao baseline no `verify`
pós-run (exit 0).

Após reboot com o mesmo disco de dados e a mesma imagem de boot, Run 2
registrou **`PERSIST_OK count=1`**. O `verify` final também passou; setor 0 e
áreas externas continuam intactos. O SHA-256 completo do disco após Run 1 foi
`17741f7bd2bdfb92e47c314116da7cf3b0f85075fba8d143348648dfa6290f8d`; Run 2
deixou o hash completo idêntico, confirmando que a releitura não gravou.
Não ocorreu `MFS: block special safecopy failed`.

Logs e verificações: [`serial Run 1`](./_tools/test-results/girotron-hdc-rawprobe-capacity-run1-serial.log),
[`verify Run 1`](./_tools/test-results/girotron-hdc-rawprobe-capacity-run1-verify-after.txt),
[`serial Run 2`](./_tools/test-results/girotron-hdc-rawprobe-capacity-run2-serial.log),
[`verify Run 2`](./_tools/test-results/girotron-hdc-rawprobe-capacity-run2-verify-after.txt),
[`QMP Run 1`](./_tools/test-results/girotron-hdc-rawprobe-capacity-run1-query-block.json)
e [`QMP Run 2`](./_tools/test-results/girotron-hdc-rawprobe-capacity-run2-query-block.json).

## Histórico (até 2026-11-17): persistência HDC crua em IDE/QEMU

A etapa atual usa um disco IDE QEMU separado, `/dev/c0d1`, com uma partição
dedicada 0xDA de 64 MiB iniciando no LBA 2048. O journal opera em setores
relativos à partição; não usa FAT32 nem depende do MFS para persistir. A
imagem de boot continua em snapshot, e a formatação só pode ser iniciada pela
confirmação explícita no desktop.

A imagem de boot de teste foi criada sem sobrescrever a candidata anterior:
[`girotron-hdc-raw-ide-test.img`](./_tools/downloads/girotron-hdc-raw-ide-test.img)
(109.817.856 bytes, SHA-256
`ee9df7140c0df71c8ebc365b70b315c19a6783ce90800bc34443710213b532ac`). O disco
dedicado e o hash-base anterior à formatação estão em
[`girotron-hdc-ide-data.img`](./_tools/test-results/girotron-hdc-ide-data.img)
e [`girotron-hdc-ide-before.json`](./_tools/test-results/girotron-hdc-ide-before.json).
Os testes locais do journal, replay, compactação e limites MBR passaram; isso
não substitui a validação de gravação e recuperação no guest.

**Diagnóstico atual (sem escrita persistente no disco de dados):** foi criada
separadamente a imagem
[`girotron-hdc-ide-diagnostic.img`](./_tools/downloads/girotron-hdc-ide-diagnostic.img)
(SHA-256 `5cfdca0f76e601008357850d385de060b8de7ac731cd74a03a4409acab8369fc`),
com a entrada serial de diagnóstico e log do `rc.local`. No QEMU, o erro
observado ocorre antes de o serviço HDC ser iniciado: `service up` recebe
`Request 0x700 to RS failed: specified endpoint is not alive (error 215)` em
30 tentativas e encerra com código 215. Portanto, a ausência do endpoint é
consequência; este rastro ainda não chega à abertura de `/dev/c0d1` nem ao
replay do journal. A entrada serial não ativa o framebuffer VBE, por isso o
errno mostrado pela UI original (`erro 2x`) continua sem confirmação.
O rootfs tem os binários `rs`/`girotron_hdc` e suas entradas em
`/etc/system.conf`; a falha é anterior a qualquer consulta a `/etc/devmand`.
O `/usr/etc/rc` inicia `/usr/etc/rc.local` antes da fase `Starting services:`,
mas ainda é preciso descobrir por que RS não fica disponível durante todas as
30 tentativas.

O iniciador de diagnóstico usa o boot em snapshot e conecta também o disco IDE
com `snapshot=on`; nenhuma escrita persiste nesse arquivo. O log está em
[`girotron-hdc-ide-diagnostic-serial.log`](./_tools/test-results/girotron-hdc-ide-diagnostic-serial.log).
A numeração IDE permanece `/dev/c0d1` (`ide0-hd1`). Não executar `FORMATAR` ou
`learn` nesta etapa. A próxima investigação deve descobrir por que o endpoint
RS não está disponível quando `rc.local` chama `service up`, antes de alterar
o serviço HDC, backend ou política de dispositivos. Após fechar o QEMU, o
verificador do disco confirmou `No writes were observed in the 0xDA partition`.

Depois de corrigir a inicialização, verificar que o MBR e as áreas fora da
partição não mudaram:

```powershell
python .\Test-GiroTron-HDC-Disk-Integrity.py verify `
  .\_tools\test-results\girotron-hdc-ide-data.img `
  .\_tools\test-results\girotron-hdc-ide-before.json
```

Inicie o teste com [`Iniciar-GiroTron-HDC-QEMU.cmd`](./Iniciar-GiroTron-HDC-QEMU.cmd).
O disco IDE de dados é persistente; a imagem de boot é efêmera. Não formatar o
disco por ferramentas do host nem usar esta imagem como mídia USB de dados.

## Inspiração no KolibriOS

O projeto toma como referência de engenharia o foco do KolibriOS em baixo
consumo, inicialização rápida, documentação de desenvolvimento disponível no
sistema e programas pequenos. O GiroTron continua baseado no MINIX 3: esta
referência não significa que use o kernel, a API, o formato de executáveis ou
código do KolibriOS. O protótipo é C/POSIX para manter o caminho de portabilidade
ao MINIX; não usa FASM nem depende da ABI do KolibriOS.

Referências consultadas:

- [Repositório oficial do KolibriOS](https://github.com/KolibriOS/kolibrios)
- [Guia oficial de desenvolvimento](https://wiki.kolibrios.org/wiki/Development)

## O que já faz

- Cria uma pasta `documentos` dentro da pasta de dados escolhida.
- Varre recursivamente arquivos de texto adicionados nessa pasta.
- Cria e mantém um índice vetorial HDC local para busca aproximada; reutiliza
  vetores cujo caminho, tamanho e data de modificação não mudaram.
- Guarda o índice em `.girotron-index-v1.tsv`, fora da pasta de documentos.
- Oferece os comandos `scan`, `search`, `run`, `list`, `status`, `help` e
  `exit`.
- No build MINIX, `girotron --desktop` abre uma interface de framebuffer com
  janelas móveis, barra superior, dock e controles fechar/minimizar/maximizar.
- O dock abre busca HDC/SDM, lista de documentos e um lançador do console
  GiroTron. A busca fala com o serviço HDC existente; o console abre no
  terminal serial e suspende temporariamente a leitura gráfica.
- O desktop requer framebuffer VBE 32 bpp e os dispositivos `/dev/fb0`,
  `/dev/kbdmux` e `/dev/mousemux`. A imagem mantém o console VGA durante a
  leitura do kernel e dos módulos BIOS; só ativa VBE depois que os módulos,
  incluindo a raiz RAM que contém o desktop, estiverem carregados.
- Pode executar scripts pelo TinyPy 1.1 quando o runtime estiver compilado e
  instalado.
- Inclui a primeira implementação do serviço HDC/SDM de espaço de usuário
  para MINIX 3.3, com IPC em mensagens de blocos, journal persistente e
  recuperação de registros após reinício do serviço.
- No build MINIX, os comandos `learn`, `recall` e `memstatus` do console usam
  esse serviço; não estão habilitados no build portátil de host.
- O serviço publica seu endpoint em `/var/run/girotron-hdc.endpoint`. O cliente
  lê esse arquivo e envia mensagens IPC com blocos de até 40 bytes; não usa
  descoberta pelo DS nem grants safecopy.
- `scan` mantém o índice de arquivos no console local; ele ainda não envia os
  documentos automaticamente ao serviço. Use `learn <texto>` para adicionar
  manualmente uma memória de até 240 bytes.
- Trata os arquivos como dados: não executa código encontrado neles nem altera
  os originais.

A indexação atual é uma demonstração de memória vetorial HDC, não um modelo
de linguagem, banco vetorial de produção ou aprendizado autônomo do sistema.
Formatos binários, PDF e imagens não são ingeridos nesta versão. Arquivos de
texto são limitados a 1 MiB cada e apenas extensões conhecidas são indexadas.

## Compilar no MINIX 3

Com `make` e um compilador C disponíveis:

```sh
cd /usr/src/girotron-minix
make
./girotron
```

O console MINIX, incluindo o desktop e o cliente IPC de mensagens, é compilado
separadamente:

```sh
make minix-shell
./girotron-minix
```

Esse alvo deve ser compilado dentro do MINIX 3.3 com as bibliotecas e os
cabeçalhos do sistema disponíveis; ele não funciona no build Linux/Windows do
protótipo.

### Integrar o serviço HDC/SDM ao MINIX 3.3

O diretório `minix/` neste repositório contém os fontes do serviço, do console
e os cabeçalhos próprios do GiroTron, não uma cópia do MINIX. Para integrar a
versão MINIX 3.3.0, execute o aplicador de patches contra a árvore oficial:

```sh
sh /caminho/girotron-minix/minix/patches/apply-girotron-minix-patches.sh \
  /caminho/minix-src
```

O script copia apenas arquivos GiroTron ausentes, aplica os patches em ordem e
pode ser executado novamente. Se encontrar um conflito não reconhecido, para
sem tentar sobrescrever as alterações da árvore MINIX. Copie
`minix/releasetools/girotron_x86.rc` separadamente para a configuração de
imagem usada pelo seu build.

O patch `minix-3.3.0-usbd-root-ports.patch` prepara o HCD para manter
dispositivos ligados a diferentes portas raiz, fornece alocação contígua
alinhada a página para DMA e mantém o MUSB existente no índice 0. Ele não
implementa controladores USB x86 nem habilita boot USB.

O patch `minix-3.3.0-ddekit-pci-i386.patch` corrige a enumeração PCI do DDEKit,
implementa a leitura dos dados PCI usados pelos HCDs e expõe as BARs do
dispositivo. Ele não implementa HCDs nem comprova boot USB; a base xHCI e a
integração i386 descritas abaixo são componentes separados.

Há uma base local de xHCI para i386 e uma base i386 do serviço `usbd` em
`minix/drivers/usb/usbd/`. O aplicador de patches integra essas fontes ao
checkout MINIX sem sobrescrever arquivos diferentes. Os alvos i386 de `usbd`,
`usb_storage`, `usb_hub`, `mfs` e a compilação do desktop terminaram com
sucesso.

Em QEMU 11.1 (1 GiB), com xHCI em USB 2.0 (`p2=4,p3=0`) e um disco scratch de
32 MiB em `xhci.0,port=1`, o guest enumera o dispositivo e cria
`/dev/usb_disk2`. O parser de descritores usa `wTotalLength` e encontra os
endpoints bulk IN/OUT. Isso comprova enumeração e inicialização de endpoints,
mas não I/O de bloco funcional. A escrita da sonda falha com EPERM
(`no permission for system call`); não houve `READ_WRITE_OK` nem read-back
validado. Os rastros atuais ainda não localizaram se a rejeição ocorre antes
do callback de escrita, no VFS/MFS ou no driver.

A inicialização USB pós-boot espera o primeiro frame do desktop
(`/var/run/girotron.desktop.ready`) e inicia `usbd` sem bloquear o boot. As
solicitações explícitas do desktop chegam por uma FIFO bloqueante, sem polling
contínuo com `sleep` durante o boot. As imagens de diagnóstico reiniciam
`devmand` com `--verbose=1` e habilitam a
sonda por `USB_IO_TEST=1`. A imagem mais recente e o log serial são registrados
em [CONTINUAR-PROJETO.md](./CONTINUAR-PROJETO.md). Os testes usaram apenas
disco scratch com `snapshot=on`; nenhum pendrive físico foi gravado. Não usar
essas imagens de diagnóstico como mídia de persistência.

Uma imagem diagnóstica separada instrumenta os retornos `EINVAL` do
`bdev_gather`, para distinguir falha ao copiar o vetor de I/O de overflow dos
tamanhos. Ela não substitui a imagem candidata de persistência.

Para gerar outra imagem temporária de diagnóstico, use
`USB_IO_TEST=1` com
[`Build-GiroTron-RAMRoot-Image.sh`](./Build-GiroTron-RAMRoot-Image.sh) e
valide sempre o retorno de escrita e leitura no QEMU antes de avançar.

O Modelo B selecionado é uma raiz MINIX em RAM e uma partição FAT32 persistente
de 1 GiB no pendrive, com alvo mínimo de 2 GB. O checkout ainda não contém um
servidor FAT/FAT32 integrado; `vbfs` é VirtualBox Shared Folders, não FAT32.
I/O USB, FAT32, particionamento sem sobrescrever dados, montagem de `/home` e
journal HDC, sincronização, remoção segura e recuperação continuam pendentes.
Não afirmar persistência funcional antes de validar todas essas etapas. A
ordem e os critérios estão em
[CAMINHO-DAS-PEDRAS-PENDRIVE.md](./CAMINHO-DAS-PEDRAS-PENDRIVE.md).

O patch `minix-3.3.0-i386-generated-kernel-headers.patch` corrige a inclusão
do `procoffsets.h` gerado quando o kernel i386 é compilado em um diretório de
objetos separado. A geração de dependências do kernel foi validada com esse
ajuste. Ele não implementa HCDs nem habilita inicialização USB.

O boot do pendrive usa o BIOS para ler o bootloader, o kernel e os módulos.
Para não depender de um controlador USB no sistema iniciado, a imagem
RAM-root incorpora o sistema de arquivos completo no serviço de memória
(`imgrd`). O boot configura `rootdevname=imgrd` para que o VFS monte esse
dispositivo diretamente como raiz; não copia o MFS inteiro para `/dev/ram`,
nem executa `loadramdisk` ou `cdprobe`. O gerador protege também o `/etc/rc`
da raiz contra a liberação de `/dev/imgrd` enquanto ele for a raiz ativa.
Esse caminho é diferente de `usbroot=yes`, que tenta acessar a raiz por um
driver USB do sistema e não faz parte desta estratégia.
Para reduzir o tempo de leitura do módulo grande pelo BIOS USB, o gerador
armazena o MFS em formato zlib; o serviço `memory` o descompacta em RAM ao
iniciar. Esse passo requer 320 MiB para a imagem RAM-root e memória adicional
para os programas carregados durante o boot. A imagem final foi validada no
QEMU 11.1 com 1 GiB, `piix3-usb-uhci`, `usb-storage` e `snapshot=on`: o VFS
montou `/dev/imgrd`, `/dev/console` foi aberto com major/minor 4:0, o
`rc.local` iniciou `input`, `pckbd` e `/service/fb`, e o desktop GiroTron
apareceu. A geração de nós especiais agora concatena o mtree de `MAKEDEV`
antes da conversão `nbmtree -C -K device`, preservando major/minor na raiz MFS.
Esse teste confirma o caminho de boot BIOS via USB em QEMU, mas não testa
gravação em pendrive físico nem adiciona suporte a USB no MINIX depois do boot.

Use `Build-GiroTron-RAMRoot-Image.sh` para gerar somente
`girotron-desktop-working-usb.img` com essa raiz em RAM. O builder usa uma
ISO temporária para montar o layout BIOS USB, mas não a mantém como saída. O
gerador mantém o diretório raiz da imagem e as tabelas de caminhos em baixa LBA,
antes dos arquivos grandes, para que o bootstrap BIOS encontre `boot.cfg` e
os módulos. O menu inicia o GiroTron automaticamente. O carregador mantém o
console texto durante a leitura BIOS dos módulos e aplica o modo VBE
imediatamente depois que `module_init` termina, antes de transferir o controle
ao kernel; o desktop é iniciado pelo `rc.local` quando o framebuffer VBE está
disponível. A raiz também inclui o conjunto padrão de
dispositivos emitido por `MAKEDEV -m -s`; como `/dev/console` existe, o `init`
não executa seu próprio `MAKEDEV` durante o boot. O resultado precisa passar
por QEMU. O usuário confirmou que a imagem diagnóstica VGA anterior chega ao
login no computador físico. A nova candidata com VBE adiado ainda precisa ser
testada nesse computador; o resultado de QEMU não garante compatibilidade
física.

Para diagnosticar o início de `init` e `/etc/rc`, o patch
`minix-3.3.0-girotron-init-progress.patch` escreve marcos diretamente no
console. O gerador aceita `INIT_BINARY=/caminho/para/init` para incluir uma
compilação de diagnóstico tanto em `/sbin/init` na raiz quanto no módulo
`mod11_init`, sem alterar o `DESTDIR` de origem.

Os patches `minix-3.3.0-girotron-init-schedule.patch`,
`minix-3.3.0-girotron-init-ipc.patch`,
`minix-3.3.0-girotron-init-ipc-completion.patch` e
`minix-3.3.0-girotron-init-ipc-trace.patch` registram no serial quando o kernel
libera/agenda `init`, quando ele inicia/termina sua primeira chamada IPC e os
resultados das primeiras chamadas IPC. O patch
`minix-3.3.0-girotron-init-ipc-trace-expand.patch` estende o limite de registro
para 48 chamadas. `minix-3.3.0-girotron-vfs-exec-trace.patch` registra a
tentativa e a abertura dos executáveis do shell, do gerenciador de serviços,
do framebuffer e do desktop; `minix-3.3.0-girotron-vfs-open-trace.patch`
registra as aberturas de `/dev/console`, `/dev/tty00` e `/dev/log` durante o
bootstrap, e `minix-3.3.0-girotron-vfs-console-map-trace.patch` registra a
major/minor e o endpoint associado antes de abrir o console. O gerador aceita
`KERNEL_BINARY=/caminho/para/kernel` para incluir esse kernel de diagnóstico
sem alterar o `DESTDIR` de origem.

O patch registra serviço e comando nos builds e dá ao serviço os privilégios
MINIX necessários. Também inclui uma correção de compatibilidade no binutils
vendorizado pelo MINIX 3.3 para compiladores C++ atuais. O cliente descobre o
endpoint numérico pelo arquivo `/var/run/girotron-hdc.endpoint`, criado pelo
serviço. O rótulo `girotron.hdc.sdm` continua sendo fornecido ao RS para
gerenciamento do serviço. A configuração de inicialização está em
`minix/releasetools/girotron_x86.rc`; a imagem a instala como
`/usr/etc/rc.local`, inicia o serviço HDC pelo RS e, se o serviço framebuffer
iniciar com VBE válido, abre o desktop automaticamente. O patch de entrada
habilita explicitamente o envio de eventos pelo mouse PS/2; o MINIX já inicia
os serviços `input` e `pckbd` durante a inicialização do ramdisk tradicional.
Como o boot direto monta a raiz MFS de RAM sem executar esse `rc` do ramdisk,
o `rc.local` GiroTron inicia esses dois serviços explicitamente.

### Executar o desktop no QEMU

Use `Iniciar-GiroTron-Desktop-QEMU.cmd`; o boot seleciona automaticamente
`Iniciar GiroTron`. O `rc.local` cria os nós de entrada e framebuffer, inicia
`/service/input` e `/service/pckbd`, inicia o serviço VBE e abre o desktop
automaticamente quando o framebuffer válido está disponível. Se o framebuffer
VBE não estiver disponível, o desktop não é iniciado.

Se precisar iniciar manualmente no shell MINIX:

```sh
cd /dev && MAKEDEV input fb0
service up /service/input -dev /dev/kbdmux
service up /service/pckbd
service up /service/fb -dev /dev/fb0
girotron --desktop
```

O comando antigo `Iniciar-GiroTron-QEMU.cmd` continua usando `-kernel`, sem
executar o bootloader BIOS, e não ativa VBE. O desktop VBE não é um driver
Radeon: suporte nativo à Radeon RX 7xxx requer um driver AMD/DRM e suporte de
firmware/boot que esta versão do MINIX 3.3 não possui.

Para construir a distribuição i386 em Ubuntu/WSL a partir da raiz da árvore
MINIX (o caminho de `-T` deve corresponder ao tooldir já criado):

```sh
HOST_CFLAGS="-O -fcommon" ./build.sh -U -m i386 -O /root/obj.i386 \
  -D /root/obj.i386/destdir.girotron \
  -T /root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64 \
  -u -V MKGCC=yes -V MKLLVM=no \
  -V MKLIBCXX=no -V MKLIBSTDCXX=yes -V MKATF=no -V MKKYUA=no distribution
```

`-fcommon` permite o bootstrap do `nbmake` antigo com GCC moderno; `MKLLVM=no`
evita construir o LLVM opcional do MINIX 3.3, que não é necessário para esta
imagem e não compila com as versões atuais de GCC. `MKGCC=yes` ativa o
compilador cruzado i386, desativado por padrão ao compilar a árvore num host
Linux. O patch adapta o binutils, o `gmake` e o GCC vendorizados às versões
atuais de GCC/glibc. Ao reconstruir depois de criar uma imagem, tire
temporariamente `etc/fstab` e `usr/etc/rc.local` de `DESTDIR` durante
`distribution` e restaure-os ao final, para que `checkflist` passe. Use um
`DESTDIR` novo ao mudar opções `MK*`; reutilizar um diretório de outra
configuração pode deixar arquivos extras (por exemplo, ATF ou C++) e fazer
`checkflist` falhar.

Com a distribuição pronta, crie a ISO de teste:

```sh
CREATE_IMAGE_ONLY=1 \
USRSIZEARG="-x 5" HOMESIZEARG="-b 32768 -i 4096" \
DESTDIR=/root/obj.i386/destdir.girotron \
RC=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron_x86.rc \
IMG=/root/minix-src/girotron-minix.iso \
IMG_DIR=/root/obj.i386/girotron-img \
./releasetools/x86_hdimage.sh -i
```

Escolha um `IMG_DIR` que ainda não exista. O script remove esse diretório
temporário e o arquivo indicado por `IMG` antes de gerar a imagem.

O `pckbd` também está no ramdisk inicial, embutido no módulo `/service/memory`
(`mod06_memory`). Ao alterá-lo, atualizar apenas
`${DESTDIR}/service/pckbd` não muda o driver iniciado durante o boot:
reconstrua o ramdisk inicial, o driver de memória e os módulos de boot antes
de gerar a imagem.

Por padrão o serviço usa `/var/girotron-hdc.journal`; para mudar o arquivo,
passe `GIROTRON_HDC_JOURNAL=<caminho>` entre os parâmetros de inicialização do
serviço reconhecidos por `env_get_param` e garanta que o diretório exista e
seja gravável. O journal é restringido ao modo 0600. Cada registro é limitado
a 240 bytes e o serviço armazena no máximo 256 registros. Os registros são
compartilhados por todos os clientes desse serviço: não envie dados privados
ou segredos. A interface IPC destina-se a clientes confiáveis, não implementa
autenticação por usuário nem isolamento entre usuários.

O serviço salva cada registro antes de confirmá-lo ao cliente. Um registro
final interrompido é descartado na inicialização; linhas completas corrompidas
ou falhas de persistência causam erro explícito, em vez de iniciar com uma
memória silenciosamente incompleta.

O núcleo HDC/journal portável tem um teste local:

```sh
make test-hdc-store
```

Ou compile diretamente:

```sh
cc -O2 -Wall -Wextra -std=c99 -o girotron src/girotron.c
```

Para usar outra pasta de dados:

```sh
./girotron /usr/home/girotron
```

Coloque arquivos em `documentos/` dentro da pasta de dados e use `scan` no
prompt do GiroTron. Por exemplo:

```sh
cp /usr/home/usuario/notas.txt /usr/home/girotron/documentos/
```

## Executar scripts TinyPy

O comando `run` inicia um processo separado e passa o nome do script como
argumento — não por um shell. Configure o executável com
`GIROTRON_TINYPY` ou deixe um binário chamado `tinypy` no `PATH`:

```sh
export GIROTRON_TINYPY=/usr/local/bin/tinypy
./girotron
```

No prompt:

```text
girotron> run /usr/home/usuario/hello.py
```

Há um exemplo mínimo em `examples/tinypy_hello.py`; depois de copiar este
projeto para o MINIX, execute:

```text
girotron> run examples/tinypy_hello.py
```

Este código usa o TinyPy 1.1 da pasta fornecida pelo usuário. Essa versão tem
uma VM pequena e executa apenas um subconjunto de Python: **não é CPython** e
não fornece NumPy, Tkinter nem compatibilidade para executar o HDC/SDM Python
existente. O TinyPy 1.1 também precisa ser inicializado pelo seu compilador
bootstrap, escrito para Python 2; o `setup.py` fornecido não é compatível
diretamente com Python 3.

Fluxo de build documentado pelo TinyPy 1.1:

1. Em um host Linux com Python 2 e GCC, rode `python setup.py linux` na raiz
   da distribuição. O `setup.py` também invoca o comando `python` nos passos
   filhos, portanto esse nome precisa apontar para Python 2 durante o build.
2. Copie a distribuição e os arquivos gerados, incluindo
   `tinypy/mymain.c` e `tinypy/bc.c`, para a máquina MINIX 3.
3. Na raiz deste projeto no MINIX, compile a VM para o MINIX com:

   ```sh
   make tinypy TINYPY_DIR=/usr/src/tinypy-1.1
   GIROTRON_TINYPY=./tinypy ./girotron
   ```

   `TINYPY_DIR` deve apontar para a raiz da distribuição que contém `tinypy/`.
   O binário Linux produzido no passo 1 **não** roda no MINIX; a etapa 3 compila
   o código e o bytecode gerado para o sistema-alvo.

Exemplos e testes do TinyPy devem ser executados em uma VM primeiro. A versão
1.1 inclui a função `system()` e não promete sandbox; rode somente scripts em
que confia. O índice de documentos do GiroTron não executa arquivos encontrados
nas pastas de dados.

## Registros históricos de imagem e validação

Única imagem de disco mantida em `_tools/downloads`:
[`_tools/downloads/girotron-desktop-working-usb.img`](./_tools/downloads/girotron-desktop-working-usb.img)
(85.344.256 bytes; SHA-256
`b9f81bba3339d138391d193d88d811c22df803c6603aaa6e05dc70824b5b2fbe`). O teste
em QEMU passou, mas o usuário informa que o boot por pendrive não funciona no
computador; não considere a imagem pronta para hardware real. A captura do
desktop está em
[`_tools/test-results/girotron-desktop-working-qemu-screen.preview.png`](./_tools/test-results/girotron-desktop-working-qemu-screen.preview.png);
o log serial está em
[`_tools/test-results/girotron-desktop-working-qemu-serial.log`](./_tools/test-results/girotron-desktop-working-qemu-serial.log).

### Iniciar no QEMU no Windows

Dê duplo clique em [`Iniciar-GiroTron-QEMU.cmd`](./Iniciar-GiroTron-QEMU.cmd)
na pasta do projeto. O iniciador carrega o kernel e os módulos MINIX de
`_tools/qemu` diretamente no QEMU e conecta a imagem como disco IDE; não
depende do firmware dar boot autônomo pela ISO. Usa QEMU em
`C:\Program Files\qemu`, 512 MiB de RAM e o parâmetro `-snapshot`, que descarta
as alterações ao fechar a VM. A ISO final é selecionada primeiro, com
`girotron-minix.iso` como alternativa. Como o MINIX foi configurado com
`console=tty00`, a inicialização e o prompt aparecem na própria janela de
terminal aberta pelo `.cmd`, não numa janela gráfica do QEMU.

Na candidata final, o console indexou e buscou um arquivo de texto em
`/root/girotron-data/documentos`. `memstatus`, `learn` e `recall` passaram,
inclusive com texto maior que um bloco IPC de 40 bytes. Depois de
`service refresh girotron.hdc.sdm`, o serviço recarregou o journal e os dois
registros continuaram disponíveis. A VM usou snapshot; a persistência após
reinicialização completa da máquina não foi verificada.

O teste do caminho de console carregou o kernel e os módulos MINIX 3.3
diretamente no QEMU e usou a imagem como disco. Durante a inicialização também
apareceu o aviso `SYSTEM: denied request 44`; ele não impediu os testes
descritos, mas sua origem ainda não foi isolada.

### Histórico: boot experimental por USB anterior à validação HDC integrada

[`Build-GiroTron-RAMRoot-Image.sh`](./Build-GiroTron-RAMRoot-Image.sh) gera a
imagem de boot BIOS USB com o root filesystem inteiro embutido e montado da
RAM. O QEMU 11.1 confirmou o boot usando `-m 1024`,
`-drive if=none,id=u,format=raw,file=<img>,snapshot=on`,
`-device piix3-usb-uhci` e
`-device usb-storage,drive=u,bootindex=0`. O boot não executa `cdprobe` nem
procura CD. HCDs MINIX continuam necessários para usar dispositivos USB
depois que o sistema iniciar; o caminho de persistência não está
implementado/testado. Uma candidata anterior está em
[`_tools/test-results/girotron-vga-start-desktop-branded.img`](./_tools/test-results/girotron-vga-start-desktop-branded.img).
No teste QEMU, o menu e a leitura de `/mod06_memory` ficaram visíveis em VGA.
Após os módulos BIOS terminarem de carregar, o bootloader ativa VBE antes de
iniciar o kernel; depois que a raiz RAM está operacional, `rc.local` inicia o
framebuffer e o desktop. O serial registrou `rc.local started`, `framebuffer
service active` e `launching desktop`. Como `console=console` envia mensagens
do kernel para VGA, o log serial não permite afirmar que não houve outros
erros do kernel/TTY; a captura mostra o desktop ativo e a VM permaneceu aberta
por pelo menos 30 segundos. O log serial também não contém uma linha explícita
da montagem MFS; a execução de `rc.local` e do desktop confirma que o sistema
passou dessa etapa.
O usuário também confirmou que essa candidata iniciou no computador físico e
chegou ao desktop. Ao abrir o console pelo dock, porém, o sistema travou; o
console ainda não é funcional.

Comando reproduzido em QEMU 11.1, usando o identificador `u` no drive:

```text
-m 1024 -drive if=none,id=u,format=raw,file=<img>,snapshot=on
-device piix3-usb-uhci -device usb-storage,drive=u,bootindex=0
```

O teste pós-boot anterior gerou
[`_tools/downloads/girotron-desktop-ready-xhci-check.img`](./_tools/downloads/girotron-desktop-ready-xhci-check.img)
(109.776.896 bytes; SHA-256
`6b2eb8aab17d57a0af581be7a1743250abf9eedf0046575b89e1405d8343d6d6`). No
QEMU, a imagem foi inicializada como CD para isolar o teste do HCD; uma unidade
USB scratch de 32 MiB ficou ligada ao `qemu-xhci` com snapshot. O serial
registrou a prontidão do desktop e, em seguida, `starting USB host controller`.
`service up /service/usbd` não retornou em 240 segundos; isso motivou a troca
para `service -c -n up`. A imagem seguinte também não mostrou retorno da
chamada em 270 segundos, embora o desktop permanecesse visível. Portanto, nem
o aceite do pedido, nem inicialização do HCD, enumeração, armazenamento,
leitura/escrita, FAT32 ou persistência foram confirmados. Os registros desta
última execução estão em
[`_tools/test-results/girotron-usbd-async-qemu-serial.log`](./_tools/test-results/girotron-usbd-async-qemu-serial.log)
e
[`_tools/test-results/girotron-usbd-async-qemu-stderr.log`](./_tools/test-results/girotron-usbd-async-qemu-stderr.log).
Nenhum pendrive físico foi alterado e nenhuma ISO final foi criada.

Um controle QEMU sem controlador nem dispositivo USB chegou ao mesmo estado:
`starting USB host controller`, sem retorno do comando. Isso aponta para um
bloqueio no caminho de inicialização do serviço/RS anterior à dependência de
um periférico conectado; a causa ainda não foi isolada.

A imagem com a tentativa não bloqueante é
[`_tools/downloads/girotron-usbd-async-test.img`](./_tools/downloads/girotron-usbd-async-test.img)
(109.776.896 bytes; SHA-256
`26aa102839834074d392e4d5a92982418c95f94bb2854ec48c85fee8ae3e910c`). Seu
serial termina em `starting USB host controller`; a captura confirma que o
desktop continuava ativo. Não usar como candidata de persistência.

Capturas do teste: [VGA durante a leitura dos módulos](./_tools/test-results/girotron-vga-start-desktop-branded-exact.png)
e [desktop GiroTron em 1024x768](./_tools/test-results/girotron-vga-start-desktop-branded-final.png).
O desktop não exibe mais a marca MINIX na interface. O teste durou mais de
cinco minutos até os marcadores de inicialização e o desktop permaneceu ativo
por pelo menos mais 30 segundos. A imagem candidata foi testada pelo usuário
em computador físico e chegou ao desktop; o travamento ao abrir o console é
um problema conhecido ainda sem diagnóstico.

### Estado da interface gráfica

No QEMU 11.1, a opção BIOS `GiroTron VBE` inicia o desktop em
1024x768x32. Foram verificados o cursor e movimento do mouse PS/2, o clique no
dock para abrir a janela HDC, o arraste dessa janela e a digitação pelo
teclado. As opções 1 e 2 do menu continuam oferecendo modos de inicialização
sem VBE; a opção 5 abre o prompt de boot.

A interface gráfica foi validada no caminho de boot USB emulado em QEMU; a
captura mais recente mostra a área de trabalho GiroTron sem referências visuais
a outros sistemas. O usuário confirmou o boot da candidata e a chegada ao
desktop num computador físico, mas relatou travamento ao abrir o console. O
modelo do computador, a configuração de firmware e um log físico desse teste
precisam ser registrados antes de declarar compatibilidade geral. O teste
anterior no HP EliteDesk 705 G1 SFF, AMD Radeon R7, BIOS L06 v02.17, chegou ao
login com a entrada diagnóstica VGA; não se deve inferir que todo hardware
compatível com BIOS se comportará igual.
Não há driver para Radeon RX 7xxx: o vídeo usa o framebuffer VBE genérico.

## Limites e próximos passos

O desktop é um protótipo simples de framebuffer, não um sistema de janelas
completo. HDC/SDM é um serviço em espaço de usuário, não um kernel de IA nem
aprendizado autônomo. `scan` indexa arquivos no console local, mas não os envia
automaticamente ao journal HDC: use `learn <texto>` para persistir texto
manualmente. O comando `run` executa scripts TinyPy independentes; não converte
as aplicações CPython atuais para TinyPy.

Teste a imagem primeiro em uma máquina virtual. Este projeto não grava nem
modifica pendrives.
---

## AVISO CRÍTICO: `rc.local` das imagens (REGRA, 2026-12-14)

**O `rc.local` da RAM-root tem de ser, SEM EXCEPÇÃO, o da
`girotron-15b-eolita-noscan.img`** — `usr/etc/rc.local`, **109963 bytes**,
sha256 `10bf8f898e462fd3…` (verificado à parte com
`python3 _tools/tmp-dumpfile.py <root.mfs> usr/etc/rc.local /tmp/rc.local`).
É **este** o `rc` que monta as **partições reais do HD do HP EliteDesk 705 G1**.

**Qualquer alteração indevida que misture outro `rc` mais fraco quebra a montagem
das partições do HD real.** Já aconteceu: o agente substituiu o `rc.local` pelo
do projeto (`minix/releasetools/girotron_x86.rc`, **106106 bytes**, sha
`c92e5576…`) na montagem e **as unidades do HD desapareceram do Eolita**.

Regras obrigatórias:
- **NUNCA** substituir `usr/etc/rc.local` na camada llama2
  (`_tools/Make-Llama2Image.sh` não tem de o tocar).
- **NUNCA** acrescentar ao `rc` do arranque mounts novos (`procfs`, `devman`) nem
  subir `/service/devman` antes do `mount` — mexe no RS exactamente na fase em
  que o `at_wini`/`ahci` tomam o disco.
- **NUNCA** arrancar o `hdaudio` (ou outro serviço que morre) no arranque do
  desktop: coincide com a tomada do disco pelo `at_wini`/`ahci`.
- Antes de entregar: extrair o `rc.local` da imagem e confirmar **109963 bytes /
  sha `10bf8f898e462fd3…`**.---

## REGRA: som só DEPOIS de montar as partições (NUNCA no boot) — 2026-12-14

**O áudio só pode ser arrancado DEPOIS de as partições do HD estarem montadas.
NUNCA no arranque.** Arrancar o `hdaudio` (ou outro serviço de som) no arranque do
desktop coincide com a fase em que o `at_wini`/`ahci` tomam o disco e **parte as
unidades do HD real**.

Aplicação:
- `som_activate()`/o som é **a pedido** (clique/volume no desktop), depois do
  arranque e com as partições já montadas;
- **NUNCA** pôr som no `rc.local` nem no arranque do desktop;
- se o driver de som falhar, registar o estado em `/var/run/girotron-som.status`
  — não insistir nem reiniciar serviços de disco.---

## REGRA MASTER: LER o `.clinerules` ANTES de qualquer modificação no código — 2026-12-14

**LER o `.clinerules` INTEIRO antes de qualquer modificação no código.** Nenhuma
edição, build ou montagem de imagem começa sem rever o `.clinerules` e o
`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`. Em especial:
- `rc.local` = o da `girotron-15b-eolita-noscan.img` (109963 B, sha `10bf8f898e462fd3…`) — misturar outro `rc` parte as partições do HD real;
- USB/PS2: `girotron_usb_controller=ohci` **sem** `girotron_usb_legacy` em todas as opções (teclado/rato independentes da seleção);
- **som só depois de montar as partições** (nunca no boot);
- **rede a pedido** (`girotron-netinit` monta o procfs + refresca o `pci`, fora do arranque).