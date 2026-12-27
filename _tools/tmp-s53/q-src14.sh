#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
find . -name 'init.c' -path '*init*' | head