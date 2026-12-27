import re, pathlib, sys
p = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-15b-rc.local')
raw = p.read_bytes()
crlf0 = b'\r\n' in raw
s = raw.decode('utf-8')

# 1) Remover o bloco ahci_forced + sonda dd ao at_wini (prende o VFS).
pat1 = re.compile(
    r'[ \t]*ahci_forced=no\n'
    r'[ \t]*case "\$ahci_sysenv" in\n'
    r'[ \t]*1\|yes\|on\|sim\) ahci_forced=yes ;;\n'
    r'[ \t]*esac\n'
    r'.*?'
    r'boot_status "GiroTron: ahci forcado por sysenv \(ahci=\$ahci_sysenv\)"\n'
    r'[ \t]*fi\n',
    re.DOTALL)
new1 = (
    '        # GiroTron 2026-12-13 (sec. 47): SEM sonda `dd` ao c0d0 via at_wini.\n'
    '        # Num disco SATA o at_wini nao o serve e o `dd` prende o VFS (servidor\n'
    '        # unico): o desktop congela a escrever no framebuffer (medido: o boot\n'
    '        # log parava em "desktop loop: iter=105" logo depois da sonda). O ahci\n'
    '        # (SATA) e arrancado logo abaixo; se nao houver controlador AHCI o\n'
    '        # `service up` falha e o at_wini (ja de pe) fica dono do /dev/c0d0.\n')
s, n1 = pat1.subn(new1, s, count=1)
if n1 != 1:
    print('FALHOU pat1 n=%d' % n1); sys.exit(1)

# 2) Depois do ahci subir: manter (sem sonda dd, sem devolver ao at_wini).
pat2 = re.compile(
    r'[ \t]*boot_status "GiroTron: ahci ativo \(SATA\)".*?(\n[ \t]*else\n[ \t]*ahci_status=\$\?)',
    re.DOTALL)
new2 = (
    '            boot_status "GiroTron: ahci ativo (SATA)"\n'
    '            write_component_status at_wini "ativo (ahci)"\n'
    '            # Sem sonda `dd` (prende o VFS): o Eolita abre as particoes a\n'
    '            # pedido e o driver le o MBR por IRQ; fica o ahci como dono.\n'
    '            write_component_status hdc "ativo (ahci, SATA)"\n'
    '            boot_status "GiroTron: ahci dono do /dev/c0d0; particoes a pedido (Eolita)"\n'
    '            return 0\n'
    r'\1')
s, n2 = pat2.subn(new2, s, count=1)
if n2 != 1:
    print('FALHOU pat2 n=%d' % n2); sys.exit(1)

# 3) Ramo de falha do ahci: at_wini (IDE) fica dono, sem dd.
pat3 = re.compile(
    r'([ \t]*)boot_status "GiroTron: ahci indisponivel \(erro \$ahci_status\)"\n'
    r'[ \t]*if \[ "\$ahci_status" -eq 124 \]; then\n'
    r'[ \t]*write_component_status hdc "ahci: tempo esgotado"\n'
    r'[ \t]*fi\n'
    r'[ \t]*return 0\n')
def f3(m):
    i = m.group(1)
    return (i + 'boot_status "GiroTron: ahci indisponivel (erro $ahci_status)"\n' +
            i + 'if [ "$ahci_status" -eq 124 ]; then\n' +
            i + '    write_component_status hdc "tempo esgotado (ahci)"\n' +
            i + 'fi\n' +
            i + '# Sem controlador AHCI (maquina IDE): o at_wini, ja arrancado por\n' +
            i + '# quem chamou, fica dono do /dev/c0d0. Nenhuma sonda dd aqui.\n' +
            i + 'write_component_status hdc "ativo (at_wini, IDE)"\n' +
            i + 'return 0\n')
s, n3 = pat3.subn(f3, s, count=1)
if n3 != 1:
    print('FALHOU pat3 n=%d' % n3); sys.exit(1)

out = s.encode('utf-8')
p.write_bytes(out)
print('crlf_antes=%s crlf_depois=%s n1=%d n2=%d n3=%d' % (crlf0, b'\r\n' in out, n1, n2, n3))
# Mostrar a funcao reescrita
idx = s.find('start_ahci_service()')
end = s.find('\n    }\n', idx)
region = s[idx:end + 6]
print('--- start_ahci_service (' + str(region.count(chr(10))) + ' linhas, probe_disk=' + str(region.count('probe_disk')) + ')')
print(region)