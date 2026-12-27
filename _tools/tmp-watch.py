#!/usr/bin/env python3
# Observa, em ciclos curtos, a serie e a debugcon do ensaio ahdiag3
# ate aparecerem as linhas de arbitragem HDC. Nao toca em mais nada.
import pathlib, time
SER = pathlib.Path('/tmp/ahdiag3.serial.log')
DBG = pathlib.Path('/tmp/ahdiag3-seabios.log')
deadline = time.time() + 240
while time.time() < deadline:
    ser = SER.read_bytes().decode('utf-8', 'replace') if SER.exists() else ''
    dbg = DBG.read_bytes().decode('utf-8', 'replace') if DBG.exists() else ''
    hits = [ln for ln in ser.splitlines() if 'ahci' in ln or 'particoes' in ln or 'reassumiu' in ln]
    lines = [ln for ln in dbg.splitlines() if 'ahci:' in ln]
    print('--- ciclo', time.strftime('%H:%M:%S'), 'serie_ahci=%d dbg=%d' % (len(hits), len(lines)))
    for ln in hits[-6:]:
        print('  SER', ln)
    for ln in lines[-10:]:
        print('  DBG', ln)
    if any('particoes do disco SATA acessiveis' in h for h in hits) or any('ahci sem disco' in h for h in hits):
        print('VEREDITO_HDC_ATINGIDO')
        break
    time.sleep(20)
print('fim da observacao')
