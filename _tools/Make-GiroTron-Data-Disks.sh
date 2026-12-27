#!/bin/sh
# Cria o disco de dados usado no teste do Eolita, com a MESMA estrutura do PC
# real: um disco (MBR) com duas particoes primarias --
#
#   PS1 (particao 1, tipo 0x0C = FAT32) -> pastas e ficheiros
#   PS2 (particao 2, tipo 0x07 = NTFS)  -> pastas e ficheiros
#
# No QEMU entra como disco extra (index=1), pelo que o Eolita o ve como
# /dev/c0d1 com c0d1p1 (PS1) e c0d1p2 (PS2) -- exatamente o caso do HP.
set -eu

DISK=/tmp/girotron-hd-ps1ps2.img
PS1=/tmp/girotron-ps1-fat32.img
PS2=/tmp/girotron-ps2-ntfs.img
WORK=/tmp/girotron-disk-src
PS_SIZE_MB=48
SECTOR=512

rm -rf "$WORK"
mkdir -p "$WORK/DOCS" "$WORK/MUSICA" "$WORK/DOCS/SUB"

cat >"$WORK/LEIAME.TXT" <<'EOF'
GiroTron - PS1 (FAT32) do disco de teste
Este ficheiro existe para o Eolita o listar e abrir.
EOF
cat >"$WORK/DOCS/NOTAS.TXT" <<'EOF'
Notas do GiroTron (PS1/DOCS): pasta com um nivel.
EOF
cat >"$WORK/DOCS/SUB/PROFUNDO.TXT" <<'EOF'
Dois niveis: PS1/DOCS/SUB/PROFUNDO.TXT
EOF
cat >"$WORK/MUSICA/FAIXA.TXT" <<'EOF'
Marcador de musica (texto, para o Eolita poder abrir).
EOF
cat >"$WORK/NTFS.TXT" <<'EOF'
GiroTron - PS2 (NTFS) do disco de teste (leitura no Eolita).
EOF

# ------------------------- PS1: FAT32 (48 MB) ----------------------------
dd if=/dev/zero of="$PS1" bs=1M count=$PS_SIZE_MB status=none
mkfs.vfat -F 32 -n GIROPS1 "$PS1" >/dev/null
export MTOOLS_SKIP_CHECK=1
mmd -i "$PS1" ::DOCS ::MUSICA ::DOCS/SUB
mcopy -i "$PS1" "$WORK/LEIAME.TXT" ::LEIAME.TXT
mcopy -i "$PS1" "$WORK/DOCS/NOTAS.TXT" ::DOCS/NOTAS.TXT
mcopy -i "$PS1" "$WORK/DOCS/SUB/PROFUNDO.TXT" ::DOCS/SUB/PROFUNDO.TXT
mcopy -i "$PS1" "$WORK/MUSICA/FAIXA.TXT" ::MUSICA/FAIXA.TXT
echo "PS1 (FAT32):"
mdir -i "$PS1" :: 2>/dev/null | head -10

# ------------------------- PS2: NTFS (48 MB) -----------------------------
dd if=/dev/zero of="$PS2" bs=1M count=$PS_SIZE_MB status=none
mkntfs -F -q -L GIROPS2 "$PS2" >/dev/null 2>&1
ntfscp -f "$PS2" "$WORK/NTFS.TXT" /NTFS.TXT 2>/dev/null &&
    echo "PS2 (NTFS): /NTFS.TXT escrito"
if mkdir -p /tmp/girotron-ntfs-mnt 2>/dev/null &&
        ntfs-3g "$PS2" /tmp/girotron-ntfs-mnt 2>/dev/null; then
    mkdir -p /tmp/girotron-ntfs-mnt/DOCS
    cp "$WORK/DOCS/NOTAS.TXT" /tmp/girotron-ntfs-mnt/DOCS/NOTAS.TXT
    cp "$WORK/LEIAME.TXT" /tmp/girotron-ntfs-mnt/LEIAME.TXT
    sync
    umount /tmp/girotron-ntfs-mnt 2>/dev/null || true
    echo "PS2 (NTFS): pastas via ntfs-3g"
else
    echo "PS2 (NTFS): sem FUSE no ambiente; fica o ficheiro da raiz"
fi
ntfsls -l "$PS2" 2>/dev/null | head -8 || true

# --------------------- Disco com MBR e duas particoes --------------------
TOTAL_MB=$((PS_SIZE_MB * 2 + 4))
dd if=/dev/zero of="$DISK" bs=1M count=$TOTAL_MB status=none
parted -s "$DISK" mklabel msdos
# PS1 comeca no setor 2048 (1 MiB) e PS2 logo a seguir.
parted -s "$DISK" unit s mkpart primary fat32 2048 $((2048 + PS_SIZE_MB * 2048 - 1))
parted -s "$DISK" unit s mkpart primary ntfs $((2048 + PS_SIZE_MB * 2048)) $((2048 + 2 * PS_SIZE_MB * 2048 - 1))
parted -s "$DISK" set 1 lba on
parted -s "$DISK" set 1 boot on
# Copiar cada sistema de ficheiros para o inicio da sua particao.
dd if="$PS1" of="$DISK" bs=$SECTOR seek=2048 conv=notrunc status=none
dd if="$PS2" of="$DISK" bs=$SECTOR seek=$((2048 + PS_SIZE_MB * 2048)) \
    conv=notrunc status=none
sync

echo "disco do teste: $DISK"
parted -s "$DISK" unit MB print
ls -l "$DISK"