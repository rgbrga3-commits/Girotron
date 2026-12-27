#!/bin/sh
# Vigia de CPU do QEMU (lado WSL/host). Amostra a cada segundo os processos
# que mais consomem ciclos, para apanhar quem esfomeia o ciclo da interface
# (o QEMU em TCG ja' usa ~100% de um nucleo; o que interessa e' o resto).
#   uso: watch-qemu-cpu.sh [ficheiro] [segundos]
set -u
OUT=${1:-/tmp/girotron-cpu-host.log}
SECS=${2:-30}
: > "$OUT"
i=0
while [ "$i" -lt "$SECS" ]; do
    i=$((i + 1))
    printf '== t=%ss load=%s qemu=%s ==\n' "$i" \
        "$(cut -d' ' -f1-3 /proc/loadavg)" \
        "$(ps -eo pcpu,comm | awk '$2 ~ /qemu/ {s += $1} END {printf "%.1f%%", s}')" \
        >> "$OUT"
    ps -eo pcpu,pid,ppid,comm --sort=-pcpu | head -8 >> "$OUT"
    sleep 1
done
echo "vigia do host: $SECS amostras em $OUT"