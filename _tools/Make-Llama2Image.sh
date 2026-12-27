#!/bin/sh
# Monta a imagem do PORTE DO LLAMA2 sobre a imagem entregavel da linhagem 15b:
#   entrada : _tools/downloads/girotron-15b-eolita-noscan.img   (ja funcional)
#   saida   : _tools/downloads/girotron-15b-llama2.img          (nome distinto)
#
# Substitui o Eolita (com as mudancas da sonda: "sonda.md" e captura de 255) e
# acrescenta os utilitarios independentes /usr/bin/girotron_llm,
# /usr/bin/girotron_player e /usr/bin/sonda. NAO toca em ahci/block/rc.local.
#
# Uso:
#   sh _tools/Make-Llama2Image.sh [imagem-de-entrada] [imagem-de-saida]
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IN=${1:-$T/downloads/girotron-15b-eolita-noscan.img}
OUT=${2:-$T/downloads/girotron-15b-llama2.img}
EOLITA=/root/obj.i386/destdir.i386/usr/bin/girotron
LLM=/root/obj.i386/destdir.i386/usr/bin/girotron_llm
PLAYER=/root/obj.i386/destdir.i386/usr/bin/girotron_playe
PKGIN=/root/obj.i386/destdir.i386/usr/bin/girotron_pkgin
SONDA=/root/obj.i386/destdir.i386/usr/bin/sonda

if [ ! -f "$IN" ]; then echo "falta a imagem base: $IN" >&2; exit 1; fi
if [ ! -f "$LLM" ]; then
    echo "falta $LLM (corra _tools/tmp-build-llama2.sh)" >&2
    exit 1
fi

cd "$T" || exit 1
rm -f "$OUT"

echo "== extrair ramroot da imagem base =="
python3 Patch-GiroTron-MemoryModule.py --extract "$IN" /tmp/llama-root.mfs >/dev/null

CUR=/tmp/llama-root.mfs
if [ -f "$EOLITA" ]; then
    echo "== substituir usr/bin/girotron (Eolita novo) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" usr/bin/girotron \
        "$EOLITA" /tmp/llama-root-e.mfs
    CUR=/tmp/llama-root-e.mfs
fi

echo "== adicionar /usr/bin/girotron_llm =="
python3 Patch-GiroTron-RamRootFile.py --add "$CUR" \
    usr/bin/girotron_llm "$LLM" /tmp/llama-root-llm.mfs 755
CUR=/tmp/llama-root-llm.mfs

if [ -f "$PLAYER" ]; then
    echo "== adicionar /usr/bin/girotron_player =="
    python3 Patch-GiroTron-RamRootFile.py --add "$CUR" \
        usr/bin/girotron_player "$PLAYER" /tmp/llama-root-player.mfs 755
    CUR=/tmp/llama-root-player.mfs
fi

if [ -f "$SONDA" ]; then
    echo "== adicionar /usr/bin/sonda =="
    python3 Patch-GiroTron-RamRootFile.py --add "$CUR" \
        usr/bin/sonda "$SONDA" /tmp/llama-root-sonda.mfs 755
    CUR=/tmp/llama-root-sonda.mfs
fi

# Gestor de pacotes pkgsrc/pkgin standalone: corre na Shell (capturado ou
# PTY), no console e a partir do Eolita. Nao e' o rc.local nem um servico.
if [ -f "$PKGIN" ]; then
    echo "== adicionar /usr/bin/girotron_pkgin =="
    python3 Patch-GiroTron-RamRootFile.py --add "$CUR" \
        usr/bin/girotron_pkgin "$PKGIN" /tmp/llama-root-pkgin.mfs 755
    CUR=/tmp/llama-root-pkgin.mfs
    echo "== adicionar /usr/bin/pkgin (alias) =="
    python3 Patch-GiroTron-RamRootFile.py --add "$CUR" \
        usr/bin/pkgin "$PKGIN" /tmp/llama-root-pkgin2.mfs 755
    CUR=/tmp/llama-root-pkgin2.mfs
fi

TOKENIZER=$T/models/tokenizer.bin
if [ -f "$TOKENIZER" ]; then
    echo "== embutir tokenizer.bin (/usr/bin/tokenizer.bin) =="
    python3 Patch-GiroTron-RamRootFile.py --add "$CUR" \
        usr/bin/tokenizer.bin "$TOKENIZER" /tmp/llama-root-tok.mfs 644
    CUR=/tmp/llama-root-tok.mfs
fi

# O modelo TinyChat15M.bin NAO e' embutido na RAM-root: o modulo MOD06_MEMORY
# reserva ~109 MB comprimidos e o modelo (58 MB) levaria o fluxo a ~154 MB, o
# que exigiria mudar o layout do ISO. O modelo vive na FAT (/dev/c0d0p2) e o
# servico copia-o para /tmp -- a RAM-root de 448 MiB (RAMROOT_SIZE) da folga a
# essa copia.

# O rc.local (2026-12-20, AUTORIZADO pelo operador): a base continua a ser o
# da eolita-noscan (o que monta as unidades do HD), mas com DUAS alteracoes
# cirurgicas documentadas no proprio ficheiro:
#   - o /service/hdaudio deixa de arrancar no boot (regra do AGENTS.md: som so'
#     depois de montar as particoes) -- fica apenas a preparacao de /desktop/sons;
#   - o bloco girotron_net_auto (rede no arranque) e' removido: a rede so'
#     arranca a pedido (inet/rede no console, botao INET, ou o modal de internet).
# O resto do ficheiro e' byte-a-byte o da base. Nada de mounts/servicos de disco
# e' tocado.
RC_LOCAL=$T/../minix/releasetools/girotron-15b-rc.local
if [ -f "$RC_LOCAL" ]; then
    echo "== actualizar usr/etc/rc.local (sem hdaudio no boot, sem net_auto) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" usr/etc/rc.local \
        "$RC_LOCAL" /tmp/llama-root-rc.mfs
    CUR=/tmp/llama-root-rc.mfs
fi

# /etc/girotron-netinit: versao do projeto (monta procfs + refresh do pci A
# PEDIDO; recusa qualquer ativacao automatica sem GIROTRON_NET_REQUEST=1).
NETINIT=$T/../minix/releasetools/girotron-netinit.sh
if [ -f "$NETINIT" ]; then
    echo "== actualizar etc/girotron-netinit (rede a pedido) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" etc/girotron-netinit \
        "$NETINIT" /tmp/llama-root-net.mfs
    CUR=/tmp/llama-root-net.mfs
fi

# /etc/girotron-devmand-run: versao do projeto (2026-12-18). A da base
# escrevia o estado do devmand com `>` direto e a sonda mostrou
#   cannot create /var/run/girotron-devmand.status: is a directory
# -- o "TERMINOU" perdia-se e o estado ficava em EXECUTANDO para sempre. A do
# projeto publica por tmp+rename e remove o diretorio se o caminho o for.
DEVMAND_RUN=$T/../minix/releasetools/girotron-devmand-run.sh
if [ -f "$DEVMAND_RUN" ]; then
    echo "== actualizar etc/girotron-devmand-run (estado por tmp+rename) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" etc/girotron-devmand-run \
        "$DEVMAND_RUN" /tmp/llama-root-devrun.mfs
    CUR=/tmp/llama-root-devrun.mfs
fi

# Driver HDA reconstruido da fonte do projeto (74819 B). O da base morria ao
# arrancar no HP ("endpoint is not alive"); este e' o que o som A PEDIDO usa.
# (Nao e' o rc.local: o rc.local mantem-se o da eolita-noscan.)
HDA=/root/obj.i386/destdir.i386/service/hdaudio
if [ -f "$HDA" ]; then
    echo "== actualizar service/hdaudio (HDA/AMD, a pedido) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" service/hdaudio \
        "$HDA" /tmp/llama-root-hda.mfs
    CUR=/tmp/llama-root-hda.mfs
fi

# usbd reconstruido da fonte do projeto (2026-12-17): o rasto "setup
# device/endpoint" era escrito a CADA transferencia -- nos polls de interrupcao
# do teclado/rato (10 ms) isso mantinha /var/run/girotron-hdc.log a encher e a
# ser truncado sem parar e o usbd a escrever o registo em vez de servir os URBs.
# O da base nao tem esta correcao.
USBD=/root/obj.i386/destdir.i386/service/usbd
if [ -f "$USBD" ]; then
    echo "== actualizar service/usbd (rasto por transferencia so' uma vez) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" service/usbd \
        "$USBD" /tmp/llama-root-usbd.mfs
    CUR=/tmp/llama-root-usbd.mfs
fi

# S44H..S44L (2026-12-22): drivers de rede reconstruidos sobre o libsys
# corrigido.  O libsys do projeto (minix/lib/libsys/arch/i386/tsc_util.c)
# alocava `struct cpu_info cpu_info[CONFIG_MAX_CPUS]` com CONFIG_MAX_CPUS=1
# (16 bytes) e chamava sys_getinfo(GET_CPUINFO, ..., val_len=0); o kernel SMP
# (CONFIG_MAX_CPUS=4) copia 4*16 = 64 bytes -> 48 bytes de escrita fora do
# buffer, na pilha do chamador.
#   - e1000: sef_cb_init_fresh() chama tsc_calibrate() -> o driver MORRIA no
#     arranque (o RS respondia EDEADEPT=215 ao `service -c up /service/e1000`);
#     com a correcao fica vivo (0 / 16).
#   - rtl8169 (o Ethernet do HP EliteDesk 705 G1, 10ec:8168): chama
#     micro_delay() no caminho do DL_CONF (mdio_read/mdio_write) -> com o
#     buffer pequeno a pilha ficava estragada e o DL_CONF nunca era
#     respondido (o inet espera para sempre -> `SEM-IP driver=rtl8169`).
# S44AD (2026-12-22): os binarios tem de vir do objdir DA IMAGEM
# (/root/obj.i386-nonpae, arvore /root/minix-nonpae-fix-ps2, phys_bytes de 32
# bits).  Os do /root/minix-src/obj tem phys_bytes de 64 bits desde o type.h de
# 2026-12-04 e o VM da imagem le' val_len=0 -> vm_map_phys EINVAL (-22).
# E o libsys.a que o linker usa e' o de DESTDIR=/root/minix-src/obj/destdir.i386
# (wrapper nbmake-i386): tem de ter o tsc_calibrate corrigido -- ver
# _tools/tmp-s44ad-build.sh e _tools/S44-DIAGNOSTICO-REDE.md sec. 7.
E1000=/root/obj.i386-nonpae/minix/drivers/net/e1000/e1000
if [ -f "$E1000" ]; then
    echo "== actualizar service/e1000 (libsys GET_CPUINFO corrigido) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" service/e1000 \
        "$E1000" /tmp/llama-root-e1000.mfs
    CUR=/tmp/llama-root-e1000.mfs
fi
RTL8169=/root/obj.i386-nonpae/minix/drivers/net/rtl8169/rtl8169
if [ -f "$RTL8169" ]; then
    echo "== actualizar service/rtl8169 (libsys GET_CPUINFO corrigido) =="
    python3 Patch-GiroTron-RamRootFile.py --replace "$CUR" service/rtl8169 \
        "$RTL8169" /tmp/llama-root-rtl8169.mfs
    CUR=/tmp/llama-root-rtl8169.mfs
fi

echo "== substituir o modulo de memoria e gravar a imagem =="
python3 Patch-GiroTron-MemoryModule.py --replace "$IN" "$CUR" "$OUT"

echo "imagem: $OUT"
sha256sum "$OUT"

