#!/bin/sh
# Teste isolado do mecanismo de despejo de RAM do QEMU (HMP vs QMP).
qemu-system-x86_64 -version | head -n 1
rm -f /tmp/t1.bin /tmp/t2.bin /tmp/hmp.log /tmp/qmp.log

printf 'pmemsave 0 4096 /tmp/t1.bin\nquit\n' | timeout 30 qemu-system-x86_64 \
    -M pc -m 64 -display none -monitor stdio -serial none >/tmp/hmp.log 2>&1
echo "--- HMP:"
ls -l /tmp/t1.bin 2>&1 | tail -1
grep -a 'unknown command' /tmp/hmp.log | head -2

{
  printf '{"execute":"qmp_capabilities"}\n'
  printf '{"execute":"pmemsave","arguments":{"val":0,"size":4096,'
  printf '"filename":"/tmp/t2.bin"}}\n'
  printf '{"execute":"quit"}\n'
} | timeout 30 qemu-system-x86_64 -M pc -m 64 -display none -qmp stdio \
    -serial none >/tmp/qmp.log 2>&1
echo "--- QMP:"
ls -l /tmp/t2.bin 2>&1 | tail -1
grep -o '"error".\{0,90\}' /tmp/qmp.log | head -3
echo FIM-TESTE
