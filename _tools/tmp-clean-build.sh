#!/bin/sh
# tmp-clean-build.sh - matar builds concorrentes, provar fonte, build unico
pkill -9 -f tmp-make-deliverable 2>/dev/null
pkill -9 -f tmp-build 2>/dev/null
pkill -9 -f nbmake 2>/dev/null
pkill -9 -x qemu-system-i386 2>/dev/null
sleep 2
echo "===PROCS==="; ps -ef | grep -e deliverable -e nbmake -e qemu-system | grep -v grep
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "===FONTE (projecto)==="; wc -c $F
printf "Shell CMD="; grep -c "Shell CMD" $F
printf "SHELL PTY="; grep -c "SHELL (PTY" $F
printf "intercept="; grep -c "shell_pty_intercept" $F
printf "colorida="; grep -c "colorida" $F || true
printf "F12="; grep -c "INPUT_KEY_F12" $F
