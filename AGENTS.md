# Regra de fidelidade dos testes QEMU

Atualizado em 2026-12-06 13:26 -03:00.

Para qualquer teste QEMU desta base destinado ao HP EliteDesk 705 G1
(BIOS de 2014, Radeon R7):

- Use o perfil padrao de `_tools/Run-GiroTron-QEMU-Image.py`: quatro CPUs,
  `Opteron_G5` (aproximacao AMD disponivel, nao o APU exato), maquina `q35`
  (chipset Intel Q35/ICH9 aproximado) e `ati-vga` (adaptador ATI generico,
  nao Radeon R7).
- Nao use CPU Intel como Haswell para validar este alvo. Se uma investigacao
  exigir outro modelo, identifique-a como teste auxiliar, nao como validacao
  de hardware do HP.
- QEMU nao emula o BIOS HP de 2014, o FCH AMD da placa, nem a Radeon R7. Registre
  no resultado os modelos efetivamente selecionados e essas limitacoes; nao
  descreva a configuracao como emulacao exata do computador.
- Registre tambem o acelerador QEMU e preserve os avisos do stderr: TCG pode
  nao implementar todas as extensoes do modelo de CPU anunciado.
- Considere um teste visivel aprovado somente quando a interface do sistema
  estiver pronta. A linha de handoff VBE, por si so, nao comprova boot.
- O teste de boot visivel tem limite de seis minutos. Se a interface GiroTron
  nao aparecer nesse periodo, marque o teste como FAIL/invalido; nao promova a
  imagem nem trate uma tela parcial como sucesso.
- Depois de um FAIL, inspecione a memoria e o estado do guest por QMP (incluindo
  CR0/CR3/CR4, EIP, pilha e mensagens do kernel) antes de alterar fontes.
  Quando PAE/AVX coincide com perda de SMP, confira o estado de inicializacao
  de cada AP e a ordem por CPU de `fpu_init()`/XSAVE; teste o caminho SMP sem
  AVX apenas como diagnostico, nunca como validacao AVX.
---

## AVISO CRÍTICO: `rc.local` das imagens (REGRA, 2026-12-14)

**O `rc.local` da RAM-root tem de ser, SEM EXCEPÇÃO, o da
`girotron-15b-eolita-noscan.img`** — `usr/etc/rc.local`, **109963 bytes**,
sha256 `10bf8f898e462fd3…` (verificado à parte com
`python3 _tools/tmp-dumpfile.py <root.mfs> usr/etc/rc.local /tmp/rc.local`).
É **este** o `rc` que monta as **partições reais do HD do HP EliteDesk 705 G1**.

**ATUALIZAÇÃO 2026-12-20 (autorizada pelo operador):** o `rc.local` da imagem
tem agora **duas alterações cirúrgicas** sobre o da `eolita-noscan` (nada de
mounts nem de serviços de disco foi tocado):

- `/service/hdaudio` **deixa de arrancar no boot** (`girotron_start_hdaudio` ->
  `girotron_prepare_audio`, que só prepara `/desktop/sons`, o WAV de abertura e
  o atalho `/sons`); o som arranca A PEDIDO;
- o bloco `girotron_net_auto` (rede no arranque) foi **removido**: a rede só
  arranca a pedido (`inet`/`rede` no console, botão INET ou o modal de
  internet; o `/etc/girotron-netinit` recusa qualquer outra origem).

Novo tamanho/sha de referência: **108945 bytes**,
sha256 `59a01fedc684f697d2783a07421936d7221c1998b0369ffe3c67d3952723f30d`
(`minix/releasetools/girotron-15b-rc.local`, instalado pelo
`_tools/Make-Llama2Image.sh`). Ver `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`
§8.23.

**Qualquer alteração indevida que misture outro `rc` mais fraco quebra a montagem
das partições do HD real.** Já aconteceu: o agente substituiu o `rc.local` pelo
do projeto (`minix/releasetools/girotron_x86.rc`, **106106 bytes**, sha
`c92e5576…`) na montagem e **as unidades do HD desapareceram do Eolita**.

Regras obrigatórias:
- **NUNCA** acrescentar ao `rc.local` mounts novos (`procfs`, `devman`) nem
  subir `/service/devman` antes do `mount` — mexe no RS exactamente na fase em
  que o `at_wini`/`ahci` tomam o disco.
- **NUNCA** arrancar o `hdaudio` (ou outro serviço que morre) no arranque do
  desktop: coincide com a tomada do disco pelo `at_wini`/`ahci`.
- Antes de entregar: extrair o `rc.local` da imagem e confirmar **108945 bytes /
  sha `59a01fedc684f697d2783a07421936d7221c1998b0369ffe3c67d3952723f30d`**.---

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

## REGRA: drivers da imagem com o objdir `/root/obj.i386-nonpae` — 2026-12-22

**Os drivers da imagem têm de ser construídos com o objdir
`/root/obj.i386-nonpae`** (árvore `/root/minix-nonpae-fix-ps2`, wrapper
`/root/obj.i386-nonpae/nbmake-i386`). **NUNCA** com `/root/minix-src/obj`:
essa árvore tem `phys_bytes` de 64 bits e o VM da imagem lê `len` em
`0x10(%ebx)` (32 bits) → `vm_map_phys` EINVAL (-22) → `panic("failed to map
hardware registers from PCI")` em ciclo. Ver `_tools/S44-DIAGNOSTICO-REDE.md`
sec. 7 e `INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` §8.30.
