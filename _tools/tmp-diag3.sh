#!/bin/bash
S=/root/minix-src
echo "=== bdr_alarm: quem chama"
grep -rn "bdr_alarm" "$S/minix/lib/" "$S/minix/include/" 2>/dev/null | head -15
echo "=== SEF alarm handlers"
grep -rn -e "SEF_CP_ALARM" -e "sef_setcb_alarm" "$S/minix/lib/" 2>/dev/null | head -15
echo "=== sys_out em drivers storage"
grep -rn "sys_out" "$S/minix/drivers/storage/" 2>/dev/null | head -10
echo "=== privilegio IO em system.conf"
grep -n -e "io " -e "IO " "$S/etc/system.conf" 2>/dev/null | head -15
echo "=== stanza tty (quem escreve na serial)"
sed -n '/^service tty$/,/^};/p' "$S/etc/system.conf" 2>/dev/null | head -30
echo "=== fim"
