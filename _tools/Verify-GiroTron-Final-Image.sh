#!/bin/sh
# Extrai o RAM-root da imagem final e confirma que o Eolita embarcado tem as
# funcionalidades novas (F8 escrita NTFS, F11 colar, F12 texto), as correcoes do
# ensaio em disco real (FLUSH CACHE, F5 do explorador, diagnostico NTFS), a
# sonda de arranque com os apontadores de 2026-11-23 (TEMPOS, REGISTO DE
# ARRANQUE do rc, RASTOS, 2a amostra), a sonda TERMINAL/rato de 2026-11-24 (o
# arranque bloqueava a escrever no ecra/serie e a interface pode arrancar sem
# dispositivos de entrada), o
# diagnostico dos tres HCDs USB 2.0 (que so saia em printf e nao chegava ao
# painel), a sonda passada para um processo filho (corria na thread da
# interface e congelava o ecra em cada relatorio), o relogio na barra de
# tarefas e, na ronda de 2026-11-24c, o inventario PCI dos controladores USB, a
# escolha do xHCI que tem portas com dispositivo e a repeticao do aviso de
# entrada parada (frames vs teclas).
#
# Sai com codigo 1 no primeiro marcador em falta ("FALHOU: ..."), para poder ser
# usado como portao antes de gravar a imagem no pendrive.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-escrita-hdc-20261123.img}
ROOT=/tmp/final-root.mfs
STRINGS=/tmp/final-root.strings
FAIL=0

trap 'rm -f "$ROOT" "$STRINGS" /tmp/extrair.log' EXIT

python3 "$P/_tools/Extract-GiroTron-RamRoot.py" "$IMG" "$ROOT" \
    > /tmp/extrair.log 2>&1
echo "extracao: $? ($(wc -c < "$ROOT") bytes)"
strings -a "$ROOT" > "$STRINGS"

check()
{
    hits=$(grep -F -c -- "$1" "$STRINGS")
    grep_status=$?
    if [ "$grep_status" -gt 1 ]; then
        return "$grep_status"
    fi
    printf '%-38s %s\n' "$1" "$hits"
    if [ "$hits" -lt 1 ]; then
        echo "FALHOU: marcador ausente no RAM-root: $1"
        FAIL=1
    fi
}

echo "-- menu 15b na imagem (nao pode escapar para a outra linhagem) --"
if dd if="$IMG" bs=1M count=1 2>/dev/null | tr -d '\000' |
        grep -aq 'menu=GiroTron (VBE; HDC USB auto 0xDA)'; then
    echo "menu=1 - GiroTron (VBE...) presente"
else
    echo "FALHOU: a imagem nao tem o menu 15b"
    FAIL=1
fi

echo "-- Eolita: ensaio em disco real --"
for s in "F8 NTFS escrita" "F8 so se aplica a NTFS" "NTFS em escrita recusado" \
        "F12 so copia o texto" "F11 cola, F6 cria pasta" "F12 copia o texto" \
        "F5 atualiza+grava" "cache gravado (FLUSH CACHE)" "DIOCFLUSH" \
        "MARCADO SUJO" "nao altera o sistema" "/dev/kbdmux"; do
    check "$s"
done

# A sonda passou a ser o binario independente /usr/bin/sonda (2026-12-18):
# SO' LE os registos de /var/run e escreve o relatorio no clipboard. As marcas
# antigas (NOS DE /dev, MONTAGEM, ESCRITA, RESIDUOS DE TIMEOUT, VEREDICTO,
# SEGUNDA AMOSTRA) deixaram de existir com o codigo que as produzia.
echo "-- sonda: binario /usr/bin/sonda e secoes do relatorio --"
for s in "sonda: nao foi possivel escrever" \
        "leitura dos registos de /var/run (so' leitura)" \
        "ESTADOS DOS SERVICOS" "MARCADORES E PID DO ARRANQUE" \
        "REGISTOS DE /var/run (copiados pelo fim)" \
        "REGISTO DE ARRANQUE" "GERENCIADOR DE STATUS" \
        "CONTROLADORES USB" "ERROS DO RC" "SERVIDOR PCI" "DEVMAND" \
        "ENTRADA USB HID" "REDE" "ENTRADA" "DESKTOP" "ARRANQUE GRAFICO" \
        "VERIFICACAO FAT" "URB STATS" "SONDA DO TERMINAL" \
        "ESCRITA NO TERMINAL" "IA - ARRANQUE" "IA - SERVICO" \
        "IA - AUTOTESTE" "AVX" "ESCRITA USB" \
        "girotron-boot.log" "girotron-status.log" \
        "girotron-clipboard.txt" "F11 no Eolita grava"; do
    check "$s"
done

# O problema de 2026-11-24 (o arranque parava a escrever no ecra/serie) ficou
# resolvido de raiz: a sonda deixou de abrir /dev/tty00 ou /dev/console. Estas
# marcas garantem que o console do desktop mostra a saida do binario e que a
# entrada (kbdmux/mousemux) continua a ser opcional.
echo "-- console: saida da sonda e entrada opcional --"
for s in "binario /usr/bin/sonda" "Sonda a correr (pid %d)" \
        "a interface abre na mesma, so com teclado" \
        "entrada completa: /dev/kbdmux e /dev/mousemux abertos"; do
    check "$s"
done

echo "-- rc: diagnostico que nao pode travar o arranque --"
for s in "terminal_echo" "terminal_copy" "terminal_dump" "terminal_ps" \
        "probe_terminal" "terminal bloqueado" "girotron_terminal_ok" \
        "girotron_input_report" "entrada kbdmux=" "rato USB nos:" \
        "init_complete=" "USB sem host" "entrada kbdmux=" \
        "girotron_usb_controller=" "GiroTron: processos:"; do
    check "$s"
done

# O sonda.txt de 2026-11-24 mostrou o usbd a morrer em "root-port scan active",
# sem uma unica linha de porta. O usbd passou a anunciar o controlador activo e
# o xHCI a listar PORTSC de todas as portas (com sugestao de EHCI quando
# nenhuma tem dispositivo).
#
# NAO voltar a exigir aqui os marcadores das rondas e..h (inventario completo,
# candidatos com dispositivos, port power do EHCI, thread do scan): essas
# mudancas fizeram o usbd tomar o EHCI/OHCI ao BIOS e o desktop ficou sem input
# no PC real. Ver a ATENCAO em usbd_i386.c.
echo "-- USB: inventario de controladores, candidatos xHCI e portas --"
for s in "USBD: active host controller" "PORTSC=" \
        "PCI USB controller(s) visible" \
        "candidate %u is %s class %06x id %04x:%04x" \
        "PORTSC=0x%08x pp=%u ccs=%u " \
        "using controller %u (%u port(s) with a device)" \
        "no xHCI controller reports a device"; do
    check "$s"
done

# Regra de segurança atual: no modo auto só se inicializa xHCI. EHCI/UHCI/OHCI
# ficam com o BIOS, a menos que o utilizador ative o opt-in de controladores
# legados ou force explicitamente um controlador.
# Ficam no binário:
#  - o motivo explícito para manter EHCI/UHCI/OHCI com o BIOS;
#  - o codigo de conclusao das transferencias e o timeout sem evento, no serial;
#  - a thread das portas separada da thread do anel de eventos.
echo "-- USB: regras anti-congelamento e diagnostico no serial --"
for s in "USBD: EHCI/UHCI/OHCI left to the BIOS" \
        "EHCI companion (OHCI) left to the BIOS" \
        "girotron_usb_legacy=1 (or force one of them)" \
        "xHCI: control completion code/actual" \
        "xHCI: transfer timeout, no completion" \
        "xhci-port" \
        "xHCI: control submit slot/port"; do
    check "$s"
done

# O ecra preto nao pode confundir-se com um desktop parado (HP EliteDesk 705 G1,
# 24-11-2026): o binario tem de trazer o registo do framebuffer, do primeiro
# frame e da 2a amostra com os registos dos controladores.
echo "-- desktop: framebuffer, frames e 2a amostra com registos --"
for s in "framebuffer %ux%u bpp=%u linha=%u bytes=%lu" \
        "primeiro frame escrito no framebuffer" \
        "nenhum evento de teclado em 10 s; %d " \
        "entrada sem eventos ha %ld s; %d " \
        "CONTROLADORES USB / USBD (girotron-hdc.log)" \
        "SERVIDOR PCI (girotron-pci-init.log)"; do
    check "$s"
done

# Os diagnosticos do EHCI/OHCI/UHCI usavam printf(), que nao entra no
# girotron-hdc.log: o relatorio do PC real (24-11-2026) nao dizia porque razao
# os tres controladores USB 2.0 nao arrancaram. Passaram a usar USB_MSG, o mesmo
# caminho do xHCI que a sonda mostra no painel.
echo "-- USB 2.0: diagnostico dos tres HCDs chega ao painel --"
for s in "no PCI class 0x0c0320 controller found" \
        "no PCI class 0x0c0310 controller found" \
        "no PCI class 0x0c0300 controller found" \
        "found PCI %s class %06x id %04x:%04x"; do
    check "$s"
done

# A sonda deixou de correr dentro do processo da interface: o comando `sonda`
# do console lanca o binario /usr/bin/sonda num filho (fork+execl), a saida vai
# para o ficheiro do slot e o filho e' recolhido por waitpid(WNOHANG). O ciclo
# da interface nunca espera nem faz I/O de disco pela sonda (2026-12-18).
echo "-- sonda: binario externo lancado pelo console (a interface nunca espera) --"
for s in "Sonda a correr (pid %d)" \
        "O relatorio fica em /var/run/girotron-clipboard.txt" \
        "sonda (binario /usr/bin/sonda, leitura de /var/run)"; do
    check "$s"
done

echo "-- barra de tarefas: relogio no lugar do titulo --"
check "%d-%m-%Y %H:%M:%S"
if grep -Fq "GIROTRON  |  VBE" "$STRINGS"; then
    echo "FALHOU: o titulo antigo da barra ainda esta no binario"
    FAIL=1
else
    printf '%-38s %s\n' "GIROTRON  |  VBE (removido)" "0"
fi

echo "-- binario do Eolita no RAM-root --"
grep -F -c -- "F8 NTFS escrita" "$STRINGS"
for s in "FAT=%d NTFS=%d" "Goto" "UP" "DN"; do
    check "$s"
done

if [ "$FAIL" -ne 0 ]; then
    echo "VERIFICACAO: FALHOU"
    exit 1
fi
echo "VERIFICACAO: OK"
