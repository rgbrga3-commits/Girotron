import re, pathlib, sys
p = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-15b-rc.local')
raw = p.read_bytes()
crlf0 = b'\r\n' in raw
s = raw.decode('utf-8')

pat = re.compile(
    r'[ \t]*if start_boot_service hdc \\\n'
    r'.*?'
    r'boot_status "GiroTron: HDC indisponivel \(erro \$hdc_status\)"\n'
    r'[ \t]*fi\n',
    re.DOTALL)
new = (
    '        # GiroTron 2026-12-13 (sec. 47): "so modulos e drivers" (pedido do\n'
    '        # operador). O girotron_hdc (persistencia) abre o /dev/c0d0 para\n'
    '        # leitura/escrita; no disco SATA esse I/O prendia o VFS (servidor\n'
    '        # unico) e congelava o desktop ~3 s depois de arrancar. Os drivers\n'
    '        # (at_wini/ahci) ficam de pe e o Eolita le as particoes a pedido.\n'
    '        write_component_status hdc "ativo (drivers; HDC a pedido)"\n'
    '        boot_status "GiroTron: drivers de disco ativos; girotron_hdc nao arranca no boot"\n')
s, n = pat.subn(new, s, count=1)
if n != 1:
    print('FALHOU n=%d' % n); sys.exit(1)

out = s.encode('utf-8')
p.write_bytes(out)
print('crlf_antes=%s crlf_depois=%s n=%d' % (crlf0, b'\r\n' in out, n))
i = s.find('active")\n')
print('--- contexto HDC')
for line in s.splitlines():
    if 'drivers de disco ativos' in line or 'drivers; HDC a pedido' in line or 'HC sec.47' in line:
        print(line)
print('girotron_hdc start restante:', s.count('start_boot_service hdc'))