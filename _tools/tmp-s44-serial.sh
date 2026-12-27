#!/bin/sh
# Mostra o eco do ensaio S44 no serial (/tmp/s44.ser).
N=${1:-40000}
tail -c "$N" /tmp/s44.ser | tr -d '\000' | \
    sed -n '/S44 DIAG/,$p' | tail -n 200
