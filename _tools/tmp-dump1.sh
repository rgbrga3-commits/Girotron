#!/bin/bash
# Extracao de troços do girotron_desktop.c para leitura (temporario).
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
D=$P/_tools
{
  echo "########## A: player_startup_sound (12040-12100)"
  sed -n '12040,12100p' "$F"
  echo "########## B: chamada 12160-12195"
  sed -n '12160,12195p' "$F"
  echo "########## C: chamada 16740-16780"
  sed -n '16740,16780p' "$F"
  echo "########## D: F3 em eolite 7040-7215"
  sed -n '7040,7215p' "$F"
} > "$D/tmp-dump1.txt" 2>&1
{
  echo "########## E: 2240-2300"
  sed -n '2240,2300p' "$F"
  echo "########## F: eolite_type_of 5255-5305"
  sed -n '5255,5305p' "$F"
  echo "########## G: shell 18120-18295"
  sed -n '18120,18295p' "$F"
  echo "########## H: draw_shell 18430-18575"
  sed -n '18430,18575p' "$F"
} > "$D/tmp-dump2.txt" 2>&1
{
  echo "########## I: pty 19119-19375"
  sed -n '19119,19375p' "$F"
} > "$D/tmp-dump3.txt" 2>&1
echo ok