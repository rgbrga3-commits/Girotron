#!/usr/bin/env python3
import pathlib, time, sys
tag = sys.argv[1] if len(sys.argv) > 1 else 'ahdiag5'
SER = pathlib.Path('/tmp/%s.serial.log' % tag)
deadline = time.time() + 300
while time.time() < deadline:
    txt = SER.read_bytes().decode('utf-8', 'replace') if SER.exists() else ''
    if 'particoes do disco SATA acessiveis (ahci)' in txt:
        print('OK_SATA_ACESSIVEL'); break
    if 'a devolver c0d0 ao at_wini' in txt:
        print('FALHA_DEVOLVE_ATWINI'); break
    if 'HDC startup worker exited' in txt:
        print('HDC_TERMINOU_SEM_VEREDITO_SATA'); break
    time.sleep(10)
else:
    print('TIMEOUT_300S')
print('--- ultimas linhas GiroTron:')
for ln in [l for l in txt.splitlines() if 'GiroTron:' in l][-10:]:
    print(ln)
