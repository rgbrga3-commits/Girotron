import re, pathlib, sys
p = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-15b-rc.local')
raw = p.read_bytes()
crlf0 = b'\r\n' in raw
s = raw.decode('utf-8')
m = re.search(r'\n([ \t]*)hdc_device=[ \t]*\n([ \t]*)hdc_usb=no\n', s)
if not m:
    print('ANCORA NAO ENCONTRADA'); sys.exit(1)
ind = m.group(2)
comment = (
 ind + "# GiroTron 2026-12-13 (sec. 47): arranque SO' com o disco HD interno.\n" +
 ind + "# O BOOT.CFG traz girotron_hdc_raw_device=auto-usb0, que mandava o arranque\n" +
 ind + "# varrer o disco USB (lento no OHCI) e adiava o at_wini/ahci para depois da\n" +
 ind + "# sonda do Eolita -- as particoes do HD ficavam OPEN=ENXIO(6). O pendrive\n" +
 ind + "# passa a ser listado no Eolita a pedido (F5); o arranque trata so' o disco\n" +
 ind + "# interno. Um girotron_hdc_raw_device=/dev/c0dN escrito a mao continua a mandar.\n" +
 ind + 'if [ "$hdc_device" = "auto-usb0" ]; then\n' +
 ind + "    hdc_device=/dev/c0d0\n" +
 ind + "fi\n"
)
whole = m.group(0)
new_block = whole.replace(ind + 'hdc_usb=no\n', comment + ind + 'hdc_usb=no\n', 1)
s2 = s[:m.start()] + new_block + s[m.end():]
out = s2.encode('utf-8')
p.write_bytes(out)
print('crlf_antes=', crlf0, 'crlf_depois=', b'\r\n' in out)
lines = s2.splitlines()
for i, l in enumerate(lines):
    if 'auto-usb0' in l and 'if [' in l:
        for j in range(max(0, i - 3), min(len(lines), i + 5)):
            print('%d: %s' % (j + 1, lines[j]))
        break