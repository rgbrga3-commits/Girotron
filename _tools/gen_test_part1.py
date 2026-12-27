import re
from pathlib import Path

PROJECT = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
TEST_PATH = PROJECT / "_tools" / "tests" / "test_girotron_sonda.py"

# Read existing test file
with open(TEST_PATH, 'r', encoding='utf-8', errors='replace') as f:
    content = f.read()

# Update the paths and imports
content = content.replace(
    'DESKTOP_PATH = PROJECT / "minix" / "commands" / "girotron" / "girotron_desktop.c"',
    '''DESKTOP_PATH = PROJECT / "minix" / "commands" / "girotron" / "girotron_desktop.c"
SONDA_PATH = PROJECT / "minix" / "commands" / "girotron_sonda" / "sonda.c"''')

content = content.replace(
    'DESKTOP = DESKTOP_PATH.read_text(encoding="utf-8", errors="replace")',
    '''DESKTOP = DESKTOP_PATH.read_text(encoding="utf-8", errors="replace")
SONDA = SONDA_PATH.read_text(encoding="utf-8", errors="replace")''')

# Update SONDA_SECTIONS
old_sections = '''SONDA_SECTIONS = (
    "TEMPOS (idade = mtime",
    "SERVICOS (leitura ao vivo)",
    "MARCADORES DE VARIANTE (/etc)",
    "PROCESSOS",
    "TERMINAL (escrita no ecra/serie",
    "NOS DE /dev",
    "MONTAGEM (somente leitura",
    "ESCRITA (prova que nao altera o volume)",
    "RESIDUOS DE TIMEOUT",
    "VEREDICTO (cadeia do arranque + prova fisica)",
    "RASTOS",
    "REGISTO DE ARRANQUE",
    "REGISTOS DO PAINEL DISK",
    "SEGUNDA AMOSTRA",
)'''

new_sections = '''SONDA_SECTIONS = (
    "ESTADOS DOS SERVICOS",
    "MARCADORES E PID DO ARRANQUE",
    "REGISTOS DE /var/run",
    "REGISTO DE ARRANQUE",
    "GERENCIADOR DE STATUS",
    "CONTROLADORES USB",
    "ERROS DO RC",
    "SERVIDOR PCI",
    "DEVMAND",
    "ENTRADA USB HID",
    "REDE",
    "ENTRADA",
    "DESKTOP",
    "ARRANQUE GRAFICO",
    "VERIFICACAO FAT",
    "URB STATS",
    "SONDA DO TERMINAL",
    "ESCRITA NO TERMINAL",
    "IA - ARRANQUE",
    "IA - SERVICO",
    "IA - AUTOTESTE",
    "AVX",
    "ESCRITA USB",
)'''

content = content.replace(old_sections, new_sections)

# Add SONDA_SOURCE_FILES after SONDA_EXTRA_STATE_FILES
content = content.replace(
    '''SONDA_EXTRA_STATE_FILES = (
    "girotron-hdc.status",
    "girotron-hdaudio.status",
    "girotron-clipboard.txt",
    "girotron-som.status",
)''',
    '''SONDA_EXTRA_STATE_FILES = (
    "girotron-hdc.status",
    "girotron-hdaudio.status",
    "girotron-clipboard.txt",
    "girotron-som.status",
)

# Ficheiros de /var/run que a sonda le (estado publicado por rc/servicos/desktop)
SONDA_SOURCE_FILES = (
    "girotron-pci.status",
    "girotron-at-wini.status",
    "girotron-hdc-boot.status",
    "girotron-hdc.status",
    "girotron-usb.status",
    "girotron-devmand.status",
    "girotron-input.status",
    "girotron-pckbd.status",
    "girotron-hdaudio.status",
    "girotron-som.status",
    "girotron-net.status",
    "girotron-ai-kernel-test.status",
    "girotron-status.log",
    "girotron-boot.log",
    "girotron-hdc.log",
    "devmand-debug.log",
    "girotron-usb-hid.log",
    "girotron-net.log",
    "girotron-input.log",
    "girotron-desktop.log",
    "girotron-vga-ui.log",
    "girotron-fat-verify.log",
    "girotron-urbstats",
    "girotron-bootlog-probe.log",
    "girotron-bootlog-write.log",
    "girotron-ai-kernel-test.log",
    "girotron-ai-kernel-test-service.log",
    "girotron-ai-selftest.log",
    "girotron-avx-test.log",
    "girotron-usb-write-error.log",
)''')

with open(TEST_PATH, 'w', encoding='utf-8') as f:
    f.write(content)
print('Part 1 updated')

