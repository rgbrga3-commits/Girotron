"""Actualiza o Verify-GiroTron-Final-Image.sh para a sonda-binario (2026-12-18).

As marcas da sonda antiga (NOS DE /dev, MONTAGEM, ESCRITA, RESIDUOS DE TIMEOUT,
VEREDICTO, SEGUNDA AMOSTRA, sonda no terminal, sonda em segundo plano) foram
produzidas por codigo que ja' nao existe: a sonda passou a ser o binario
/usr/bin/sonda (so' leitura de /var/run). O verificador passa a exigir as
secoes novas do relatorio, o clipboard e o lancamento pelo console.
"""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
            r"\Verify-GiroTron-Final-Image.sh")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

old1 = '''echo "-- sonda: apontadores do arranque real --"
for s in "TEMPOS" "idade = mtime" "SERVICOS (leitura ao vivo)" \\
        "MARCADORES DE VARIANTE" "PROCESSOS" "NOS DE /dev" "MONTAGEM" "ESCRITA" \\
        "RESIDUOS DE TIMEOUT" "VEREDICTO" "RASTOS" "REGISTO DE ARRANQUE" \\
        "REGISTOS DO PAINEL DISK" "SEGUNDA AMOSTRA" \\
        "girotron-boot.log" "girotron-pci-init.log" "devmand-debug.log" \\
        "girotron-usbd.started" "girotron-pci.lock" "girotron-timeout-" \\
        "devmand.pid" "sem driver/servico neste no" \\
        "nunca chegou a escrever" "nenhum abre para I/O"; do
    check "$s"
done
'''
new1 = '''# A sonda passou a ser o binario independente /usr/bin/sonda (2026-12-18):
# SO' LE os registos de /var/run e escreve o relatorio no clipboard. As marcas
# antigas (NOS DE /dev, MONTAGEM, ESCRITA, RESIDUOS DE TIMEOUT, VEREDICTO,
# SEGUNDA AMOSTRA) deixaram de existir com o codigo que as produzia.
echo "-- sonda: binario /usr/bin/sonda e secoes do relatorio --"
for s in "sonda: nao foi possivel escrever" \\
        "leitura dos registos de /var/run (so' leitura)" \\
        "ESTADOS DOS SERVICOS" "MARCADORES E PID DO ARRANQUE" \\
        "REGISTOS DE /var/run (copiados pelo fim)" \\
        "REGISTO DE ARRANQUE" "GERENCIADOR DE STATUS" \\
        "CONTROLADORES USB" "ERROS DO RC" "SERVIDOR PCI" "DEVMAND" \\
        "ENTRADA USB HID" "REDE" "ENTRADA" "DESKTOP" "ARRANQUE GRAFICO" \\
        "VERIFICACAO FAT" "URB STATS" "SONDA DO TERMINAL" \\
        "ESCRITA NO TERMINAL" "IA - ARRANQUE" "IA - SERVICO" \\
        "IA - AUTOTESTE" "AVX" "ESCRITA USB" \\
        "girotron-boot.log" "girotron-status.log" \\
        "girotron-clipboard.txt" "F11 no Eolita grava"; do
    check "$s"
done
'''

old2 = '''# A sonda de 2026-11-24 provou que o arranque parava a escrever no ecra/serie
# (ninguem le o /dev/console com o VBE ativo). Estas marcas exigem o teste que
# prova o bloqueio e o registo do rato (que deixou de ser opcional).
echo "-- sonda: terminal e rato (correcoes de 2026-11-24) --"
for s in "TERMINAL (escrita no ecra/serie" "O_NONBLOCK" "CAIXA CHEIA" \\
        "era aqui que o boot_status do rc ficava preso" \\
        "Rato: /dev/mousemux" "a interface abre na mesma, so com teclado" \\
        "entrada completa: /dev/kbdmux e /dev/mousemux abertos"; do
    check "$s"
done
'''
new2 = '''# O problema de 2026-11-24 (o arranque parava a escrever no ecra/serie) ficou
# resolvido de raiz: a sonda deixou de abrir /dev/tty00 ou /dev/console. Estas
# marcas garantem que o console do desktop mostra a saida do binario e que a
# entrada (kbdmux/mousemux) continua a ser opcional.
echo "-- console: saida da sonda e entrada opcional --"
for s in "binario /usr/bin/sonda" "Sonda a correr (pid %d)" \\
        "Rato: /dev/mousemux" "a interface abre na mesma, so com teclado" \\
        "entrada completa: /dev/kbdmux e /dev/mousemux abertos"; do
    check "$s"
done
'''

old3 = '''# A sonda faz open()/DIOCFLUSH/montagens: dentro do processo da interface isso
# congelava o ecra durante segundos (24-11-2026). Passou a correr num processo
# filho, com o ciclo da interface a recolher so o relatorio do ficheiro.
echo "-- sonda: segundo plano (a interface nunca espera) --"
for s in "sonda (segundo plano; a interface nao espera)" \\
        "Sonda a correr em segundo plano (pid %d)" \\
        "Sonda pronta (%lu bytes) em " \\
        "Sonda ja a correr em segundo plano (pid %d)"; do
    check "$s"
done
'''
new3 = '''# A sonda deixou de correr dentro do processo da interface: o comando `sonda`
# do console lanca o binario /usr/bin/sonda num filho (fork+execl), a saida vai
# para o ficheiro do slot e o filho e' recolhido por waitpid(WNOHANG). O ciclo
# da interface nunca espera nem faz I/O de disco pela sonda (2026-12-18).
echo "-- sonda: binario externo lancado pelo console (a interface nunca espera) --"
for s in "Sonda a correr (pid %d)" \\
        "O relatorio fica em /var/run/girotron-clipboard.txt" \\
        "sonda (binario /usr/bin/sonda, leitura de /var/run)"; do
    check "$s"
done
'''

for old, new in ((old1, new1), (old2, new2), (old3, new3)):
    assert old in text, "bloco nao encontrado: %r" % old[:70]
    text = text.replace(old, new, 1)

if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("Verify-GiroTron-Final-Image.sh actualizado")