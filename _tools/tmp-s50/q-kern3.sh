#!/bin/bash
find /root -maxdepth 5 -name kernel -type f -size +150k 2>/dev/null | head -10
echo '== modulos do iso: quem gera =='
ls /root/minix-src 2>/dev/null | head