#!/bin/sh
# Capturas de ecra do GiroTron no QEMU (WSL): desktop, Gestor de Processos e
# Shell CMD/PTY. O QEMU do Windows nao serve (o kernel do projeto usa AVX);
# aqui corre o qemu-system-i386 do WSL, com o mesmo hardware da maquina alvo
# (q35 + ati-vga + Opteron_G5 + pci-ohci).
#
# Usa `-monitor stdio` com um pipe de comandos espacados no tempo -- e' a
# forma que se revelou fiavel neste ambiente (o `-chardev pipe` deixava o
# serial vazio). A espera e' de ~85 s: o desktop aparece por volta dos 70 s e
# o PROTETOR DE ECRA' entra depois (~150 s), pelo que esperar mais apanha o
# ecra' escuro do protetor e nao a interface.
#
# Uso: tmp-qemu-shots.sh [img] [memMB] [segundos_ate_desktop]
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
MEM=${2:-1024}
BOOT=${3:-85}
OUT=$P/_tools/test-results
mkdir -p "$OUT"
rm -f "$OUT"/shot*.ppm "$OUT"/shot*.png /tmp/qemu-shots.ser /tmp/qemu-shots.qlog

(
  echo cont
  sleep "$BOOT"
  # 1) desktop
  echo "screendump $OUT/shot1-desktop.ppm"
  sleep 2
  # limpa janelas/submenus e abre o submenu do dock na 1a letra
  echo "sendkey esc"; sleep 1
  echo "sendkey tab"; sleep 1
  # 4 letras a direita -> 5a letra ('P')
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  # submenu 'P' = Persistencia HDC / Player de audio / Gerenciador de Processos
  echo "sendkey down"; sleep 1
  echo "sendkey down"; sleep 1
  echo "sendkey ret"
  sleep 6
  # 2) Gestor de Processos (le /proc/<pid>/psinfo -> PID EST %CPU MEMKB CMD)
  echo "screendump $OUT/shot2-processos.ppm"
  sleep 2
  echo "sendkey esc"; sleep 2
  # 3) Shell CMD/PTY: 7a letra ('S'); submenu 'S' = Gerenciador de Status / Shell
  echo "sendkey tab"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey right"; sleep 1
  echo "sendkey down"; sleep 1
  echo "sendkey ret"
  sleep 8
  echo "screendump $OUT/shot3-shell.ppm"
  sleep 2
  echo quit
) | qemu-system-i386 -name GiroTronShots -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qemu-shots.ser -monitor stdio \
  -no-reboot -no-shutdown >/tmp/qemu-shots.qlog 2>&1
echo "rc=$?"
ls -l "$OUT"/shot*.ppm 2>/dev/null
python3 "$P/_tools/PpmToPng.py" "$OUT"/shot1-desktop.ppm \
    "$OUT"/shot2-processos.ppm "$OUT"/shot3-shell.ppm 2>&1
