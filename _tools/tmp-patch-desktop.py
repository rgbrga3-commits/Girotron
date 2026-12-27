import re, pathlib, sys
p = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c')
s = p.read_text(encoding='utf-8', errors='surrogateescape')
orig = s

def sub1(pat, repl, flags=0):
    global s
    new, n = re.subn(pat, repl, s, count=1, flags=flags)
    if n != 1:
        print('FALHOU (n=%d): %s' % (n, pat)); sys.exit(1)
    s = new

# 1) Retry do HD: a sonda repete ate o driver (ahci) aparecer (sec. 47).
sub1(r'#define EOLITE_DIAG_RETRY 30\b', '#define EOLITE_DIAG_RETRY 20')
sub1(r'#define EOLITE_DIAG_RETRIES 3\b', '#define EOLITE_DIAG_RETRIES 45')

# 2) Flag global: so' o F5 varre o USB.
sub1(r'(static int eolite_diag_attempts;)',
     r'\1\nstatic int eolite_diag_scan_usb;  /* 1 = o pedido (F5) inclui o varrimento USB */')

# 3) Filho: varrer USB so' quando o F5 pediu.
def guard(m):
    ind = m.group(1)
    return (ind + 'if (eolite_diag_scan_usb)\n' +
            ind + '    eolite_scan_usb_disks();\n' +
            ind + 'eolite_scan_hd_disks();')
s2, n = re.subn(r'([ \t]*)eolite_scan_usb_disks\(\);\n[ \t]*eolite_scan_hd_disks\(\);', guard, s, count=1)
if n != 1:
    print('FALHOU scan_usb'); sys.exit(1)
s = s2

# 4) F5 do Eolita: pedir tambem o varrimento USB (case INPUT_KEY_F5 e' unico).
def f5(m):
    ind = m.group(1)
    return ('case INPUT_KEY_F5:\n' +
            ind + '/* GiroTron 2026-12-13 (sec. 47): o F5 e o ponto que varre o USB. */\n' +
            ind + 'eolite_diag_scan_usb = 1;\n' +
            ind + '/*')
s2, n4 = re.subn(r'case INPUT_KEY_F5:\n([ \t]+)/\*', f5, s, count=1)
if n4 != 1:
    print('FALHOU INPUT_KEY_F5 n=%d' % n4); sys.exit(1)
s = s2

# 5) Recolha no ciclo principal: fim desta sonda; as tentativas automaticas seguintes so' HD.
def poll(m):
    i1, i2, i3 = m.group(1), m.group(2), m.group(3)
    return (i1 + 'eolite_diag_pid = 0;\n' + i2 + 'eolite_diag_state = EOLITE_DIAG_DONE;\n' +
            i3 + 'eolite_verify_volumes();\n' + i3 +
            'eolite_diag_scan_usb = 0;  /* proximas tentativas automaticas nao varrem USB */')
s2, n = re.subn(r'([ \t]*)eolite_diag_pid = 0;\n([ \t]*)eolite_diag_state = EOLITE_DIAG_DONE;\n([ \t]*)eolite_verify_volumes\(\);', poll, s, count=1)
if n != 1:
    print('FALHOU poll DONE'); sys.exit(1)
s = s2

if s == orig:
    print('SEM MUDANCAS'); sys.exit(1)
p.write_text(s, encoding='utf-8', errors='surrogateescape')
print('OK: 5 edicoes aplicadas')
for key in ['#define EOLITE_DIAG_RETRIES 45', 'eolite_diag_scan_usb;', 'if (eolite_diag_scan_usb)', 'eolite_diag_scan_usb = 1;', 'eolite_diag_scan_usb = 0;']:
    print('%3dx  %s' % (s.count(key), key))