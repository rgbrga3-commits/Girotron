#!/usr/bin/env python3
import pathlib
b = pathlib.Path('/tmp/ahdiag1-ram.bin').read_bytes()
for needle in [b'wait entra', b'issue CI', b'init bar', b'init irq on', b'intr estado', b'timeout estado', b'open minor', b'porta reg', b'debugcon', b'ahci: init']:
    print(needle.decode(), '->', b.count(needle))
# tambem no binario do driver compilado
d = pathlib.Path('/root/obj.i386/destdir.i386/service/ahci').read_bytes()
print('--- binario ahci')
for needle in [b'wait entra', b'issue CI', b'init bar', b'debugcon']:
    print(needle.decode(), '->', d.count(needle))
