#!/bin/sh
# Reconstroi as bibliotecas do MINIX com a ABI do kernel em uso (non-PAE).
#
# O destdir foi populado com headers PAE (`phys_bytes` de 8 bytes), mas o
# kernel da imagem foi compilado non-PAE (`phys_bytes` de 4 bytes). Como as
# estruturas com phys_bytes aparecem em `struct minix_mem_range` e nos campos
# das mensagens IPC (ex.: m_lsys_vm_map_phys), a biblioteca pre-compilada
# escreve/le nos offsets errados e o VM recusa os mapeamentos ("unauthorized
# mapping"), mesmo com a autorizacao de memoria concedida.
#
# Este script acrescenta a condicional GIROTRON_ABI_INC aos Makefiles (na
# arvore de trabalho, nao no repositorio) e reconstroi:
#   libsys, libchardriver, libaudiodriver
set -eu

SRC=/root/minix-nonpae-fix-ps2
INC=$SRC/minix/include
NB=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-nbmake-i386-nonpae.sh

add_abi()
{
	_makefile=$1
	if [ ! -f "$_makefile" ]; then
		echo "Makefile em falta: $_makefile" >&2
		exit 1
	fi
	if grep -q GIROTRON_ABI_INC "$_makefile"; then
		return 0
	fi
	printf '\n.if defined(GIROTRON_ABI_INC)\nCPPFLAGS+=\t-I${GIROTRON_ABI_INC}\n.endif\n' \
		>>"$_makefile"
}

# Fallback da alocacao dos buffers DMA do audio.
#
# O init_buffers() da libaudiodriver pede memoria contigua fisica *abaixo de
# 16 MB* e alinhada a 64 KB. Nesta maquina essa faixa nao tem um bloco livre
# desse tamanho, pelo que a alocacao falhava ("failed to allocate dma buffer
# for a channel") e o /dev/audio nunca chegava a tocar -- o sub-dispositivo
# ficava marcado como aberto e as tentativas seguintes davam "Sub device 0 is
# already opened".
#
# O audio nao precisa de memoria baixa (o DMA do MINIX/ia32 endereca 32 bits),
# por isso acrescenta-se uma segunda tentativa sem AC_LOWER16M. A primeira
# tentativa fica intacta, para nao alterar o comportamento dos drivers que ja
# funcionam (es1370/es1371).
patch_audio_fw()
{
	_file=$SRC/minix/lib/libaudiodriver/audio_fw.c
	if [ ! -f "$_file" ]; then
		echo "audio_fw.c em falta: $_file" >&2
		exit 1
	fi
	if grep -q GIROTRON_DMA_FALLBACK "$_file"; then
		return 0
	fi
	python3 - "$_file" <<'PY'
import sys
path = sys.argv[1]
lines = open(path).read().split("\n")
target = None
for index, line in enumerate(lines):
	if "failed to allocate dma buffer for a channel" in line:
		target = index
		break
if target is None:
	sys.exit("nao encontrei o printf do init_buffers em " + path)
anchor = None
for index in range(target, max(0, target - 6), -1):
	if "if (!base)" in lines[index]:
		anchor = index
		break
if anchor is None:
	sys.exit("nao encontrei o 'if (!base)' do init_buffers em " + path)
indent = lines[anchor][:len(lines[anchor]) - len(lines[anchor].lstrip())]
fallback = [
	indent + "if (!base) { /* GIROTRON_DMA_FALLBACK (Make-HdaNonpaeLibs.sh):",
	indent + " * a zona abaixo de 16 MB pode nao ter bloco contiguo alinhado;",
	indent + " * o audio nao precisa dela. */",
	indent + "\tbase = alloc_contig(size, AC_ALIGN64K, &ph);",
	indent + "}",
]
lines[anchor:anchor] = fallback
open(path, "w").write("\n".join(lines))
PY
	echo "patch aplicado: audio_fw.c (fallback do alloc_contig)"
}

patch_audio_fw

for _lib in libsys libchardriver libaudiodriver; do
	_makefile=$SRC/minix/lib/$_lib/Makefile
	add_abi "$_makefile"
	echo "=== $_lib ==="
	cd "$SRC/minix/lib/$_lib" || exit 1
	GIROTRON_ABI_INC=$INC sh "$NB" -B all install || exit 1
done

echo LIBS-OK