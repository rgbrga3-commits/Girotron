#!/usr/bin/env python3
"""S61 (2026-12-27): cartao de prova -- o bcm5762 NUNCA correu no HP.

Quatro paineis:
  1. a sonda do HP (27-12 11:16, imagem S60): o `service up /service/bcm5762`
     deu exit=0 com `parse error` na saida e o netinit deu o driver como up;
  2. o ponto do erro: o `bounded` leu como status um `/tmp/girotron-bounded.902`
     que era um DIRECTORIO, o driver nao arrancou (rasto vazio, sem ACL no PCI)
     e o `inet` ficou pendurado no NWIOGETHSTAT;
  3. as correccoes S61 (so' o etc/girotron-netinit);
  4. o ensaio qwin-s61 no QEMU (perfil do HP, NIC e1000): rtl8169 e bcm5762
     com rasto + ACL e ENXIO em 1 s; e1000 -> DHCP -> internet.

Uso: python prova.py [saida.png]
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

TOOLS = Path(__file__).resolve().parent.parent
OUT = TOOLS / "tmp-s61/S61-driver-verificado.png"
SHA = "0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119"

FUNDO = (14, 18, 24)
PAINEL = (22, 28, 36)
TITULO = (126, 226, 126)
OURO = (240, 200, 90)
BRANCO = (226, 232, 240)
CINZA = (140, 152, 168)
VERM = (240, 120, 120)

PAINEIS = [
    ("1. SONDA DO HP 27-12 11:16 (imagem S60) -- /var/run/girotron-net.log", [
        ("a testar /service/bcm5762", BRANCO),
        ("up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 ...", CINZA),
        ("driver bcm5762: exit=0", BRANCO),
        ("service(bcm5762) disse:", CINZA),
        ("\"/usr/pkg/etc/system.conf.d/bcm5762\", line 1: parse error at ''", VERM),
        ("cannot create /tmp/girotron-bounded.902: is a directory", VERM),
        ("comando: /bin/service up /service/bcm5762 ... exit=0", BRANCO),
        ("driver=bcm5762 anunciou-se (exit=0)", OURO),
        ("inet.conf: eth0 bcm5762 0 { default; };", CINZA),
        ("DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)", VERM),
        ("DRIVER-FALHOU driver=bcm5762 (dl falhou, exit=0)", VERM),
        ("RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=nao(dl=0) ...", OURO),
    ]),
    ("2. O PONTO DO ERRO -- o driver nao chegou a correr", [
        ("rasto /var/run/girotron-bcm5762.log: VAZIO (nem `init: comecei`)", VERM),
        ("rasto do PCI: so' rtl8169_0, e1000_0, rtl8139_0, virtio_net_0", VERM),
        ("  -> NAO ha' `acl entry=.. label=bcm5762_0`: o driver nunca falou", CINZA),
        ("o `service` le' /usr/pkg/etc/system.conf.d/<label> (NAO existe nesta", BRANCO),
        ("  RAM-root) e o fopen leva o EINVAL do VFS:", CINZA),
        ("  lib/libc/gen/configfile.c -> \"<ficheiro>\", line 1: <strerror>", CINZA),
        ("  -> `parse error at ''` -> exit(1) -- mas o `bounded` deu 0:", BRANCO),
        ("  o /tmp/girotron-bounded.902 era um DIRECTORIO, `[ -s ]` verdadeiro", OURO),
        ("  e o `cat` leu o directorio -> status que nao era o do filho", OURO),
        ("no fim: /dev/null DIRECTORIO, `rmdir: permission denied` no trap e o", VERM),
        ("  guardiao a dizer `morreu sem trap` com o estado ja' escrito", VERM),
        ("e' o EINVAL do VM/VFS (pagefault/SIGSEGV 131089/131091/163858)", CINZA),
    ]),
    ("3. CORRECCOES S61 (so' o etc/girotron-netinit, 64439 B)", [
        ("service_falou_no_log: saida do service com `parse error` / `Invalid", TITULO),
        ("  argument` / `no passwd` / `not found in` / `couldn't get stat` /", CINZA),
        ("  `is a directory` -> a tentativa NAO conta, mesmo com exit=0", CINZA),
        ("driver_tem_rasto: rtl8169/bcm5762 tem de ter `anunciado` no rasto", TITULO),
        ("  (preparar_rasto <cand> trunca esse rasto antes do service up)", CINZA),
        ("bounded: /tmp/girotron-bounded.$$.$bounded_seq (um por chamada) e so'", TITULO),
        ("  conta se for ficheiro REGULAR nao vazio (`[ -f ] && [ -s ]`)", CINZA),
        ("service up ... -config /etc/system.conf.d/<cand>: um fopen so'", TITULO),
        ("derrubar_driver: traz o rasto do candidato derrubado", TITULO),
        ("guardiao: frio e honesto (so' diz `morreu` se o estado e' A-LIGAR)", TITULO),
        ("diagnostico_vfs (no SEM-DRIVER): /dev/null, /tmp e /var/run + VM/VFS", TITULO),
        ("mensagens_rede: + out of memory / bogus endpoint / handle_memory / VFS", TITULO),
    ]),
    ("4. ENSAIO qwin-s61 (QEMU, perfil do HP, NIC e1000)", [
        ("up rtl8169 ... -config /etc/system.conf.d/rtl8169 -> exit=0", BRANCO),
        ("rasto de rtl8169: init/anunciado/probe devind=2 8086:100e/ENXIO 1 s", CINZA),
        ("up bcm5762 ... -config /etc/system.conf.d/bcm5762 -> exit=0", BRANCO),
        ("rasto do PCI: acl entry=2 label=bcm5762_0 endpoint=196648 ...", OURO),
        ("rasto de bcm5762: init_buf 151552 B / anunciado / ENXIO (seen=0)", CINZA),
        ("rede: driver e1000 (3/5) -> dhcp -> ip=10.0.2.15", BRANCO),
        ("log: DL_CONF: hostaddr respondeu (52:54:00:12:34:56) / e1000=OK", CINZA),
        ("ping gw rc=0   ping publico rc=0   (OK ao fim de 0 x 5 s)", TITULO),
        ("estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet", TITULO),
        ("netinit: 16:23:11 -> 16:24:41 (90 s); /etc/system.conf.d listado", CINZA),
    ]),
]

RODAPE = [
    "Entregavel S61  sha256 %s" % SHA,
    "imagem: girotron-15b-llama2-final-menu7-model.img (S60 em .img.s60-bak, 09e12307...)",
    "etc/girotron-netinit 64439 B sha256 aee6fd4b...; service/bcm5762 108106 B (S59, intacto)",
    "testes: test_girotron_netinit.py 35 OK (5 novos S61) / suite 318, 2 falhas (pre-existentes)",
    "scan64 da RAM-root: OK (nenhum ELF 64 bits) / ensaio: _tools/tmp-s61/qwin-s61/ser.txt",
    "diario: _tools/S44-DIAGNOSTICO-REDE.md sec. 27",
]


def fonte(tam):
    for nome in ("consola.ttf", "lucon.ttf", "cour.ttf"):
        try:
            return ImageFont.truetype(nome, tam)
        except OSError:
            continue
    return ImageFont.load_default()


def main():
    saida = Path(sys.argv[1]) if len(sys.argv) > 1 else OUT
    f_tit = fonte(26)
    f_txt = fonte(17)
    f_rod = fonte(15)
    topo = 24
    larg = 1480
    alt = topo + 70
    for titulo, linhas in PAINEIS:
        alt += 44 + len(linhas) * 24 + 16
    alt += 30 + len(RODAPE) * 22 + 20

    img = Image.new("RGB", (larg, alt), FUNDO)
    d = ImageDraw.Draw(img)
    d.text((28, topo),
           "S61 (2026-12-27) -- porque o bcm5762 nunca correu no HP",
           font=f_tit, fill=TITULO)
    d.text((28, topo + 36),
           "o `service` saiu com 0 (parse error do config) e o `bounded` leu um "
           "directorio como status: o driver nao arrancou",
           font=f_txt, fill=CINZA)

    y = topo + 80
    for titulo, linhas in PAINEIS:
        h = 44 + len(linhas) * 24 + 12
        d.rectangle([24, y, larg - 24, y + h], fill=PAINEL, outline=(44, 56, 70))
        d.text((36, y + 9), titulo, font=f_txt, fill=OURO)
        yy = y + 42
        for texto, cor in linhas:
            d.text((44, yy), texto, font=f_txt, fill=cor)
            yy += 24
        y += h + 14

    for linha in RODAPE:
        d.text((32, y), linha, font=f_rod, fill=CINZA)
        y += 22
    saida.parent.mkdir(parents=True, exist_ok=True)
    img.save(saida)
    print("prova:", saida, img.size)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
