#!/usr/bin/env python3
import pathlib, time, sys
tag = sys.argv[1] if len(sys.argv) > 1 else 'ahdiag4'
SER = pathlib.Path('/tmp/%s.serial.log' % tag)
DBG = pathlib.Path('/tmp/%s-seabios.log' % tag)
deadline = time.time() + 420
while time.time() < deadline:
    ser = SER.read_bytes().decode('utf-8', 'replace') if SER.exists() else ''
    dbg = DBG.read_bytes().decode('utf-8', 'replace') if DBG.exists() else ''
    hits = [ln for ln in ser.splitlines() if 'ahci' in ln or 'particoes' in ln or 'reassumiu' in ln or 'c0d0' in ln]
    lines = [ln for ln in dbg.splitlines() if 'ahci:' in ln]
    print('--- ciclo', time.strftime('%H:%M:%S'), 'serie=%d dbg=%d' % (len(hits), len(lines)))
    for ln in hits[-8:]:
        print('  SER', ln)
    for ln in lines[-6:]:
        print('  DBG', ln)
    if any('particoes do disco SATA acessiveis' in h for h in hits):
        print('VEREDITO_OK_PARTICOES_ACESSIVEIS')
        break
    if any('a devolver c0d0' in h or 'nao abre nem' in h for h in hits):
        print('VEREDITO_FALHA_AHCI')
        break
    time.sleep(20)
print('fim')
