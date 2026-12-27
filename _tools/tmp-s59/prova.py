#!/usr/bin/env python3
"""S59 (2026-12-26): cartao de prova das correccoes (Broadcom BCM5762).

Tres paineis com o que foi provado:
  1. a sonda S58 do HP -- a placa 14e4:1687 (BCM5762) que o rtl8169 rejeitou;
  2. o ensaio qwin-s59g no QEMU (perfil do HP, NIC e1000) -- o bcm5762 arranca,
     ve' a placa errada, responde ENXIO em 1 s e o netinit segue para o e1000
     (DHCP + internet=internet);
  3. o rasto /var/run/girotron-bcm5762.log e as duas correccoes dos ensaios
     qwin-s59f/g (uid 12/EACCES e o NUL da linha).

Uso: python prova.py [saida.png]
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

TOOLS = Path(__file__).resolve().parent.parent
OUT = TOOLS / "tmp-s59/S59-bcm5762.png"
SHA = "8c29a8e7d818366c4722c434394b7913c91143eb37573b4b6fbb53319c076587"

FUNDO = (14, 18, 24)
PAINEL = (22, 28, 36)
TITULO = (126, 226, 126)
OURO = (240, 200, 90)
BRANCO = (226, 232, 240)
CINZA = (140, 152, 168)
VERM = (240, 120, 120)

PAINEIS = [
    ("1. SONDA S58 (HP EliteDesk 705 G1) -- a placa NAO e' Realtek", [
        ("dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00", BRANCO),
        ("acl entry=2 label=rtl8169_0 endpoint=163875 nrdev=10 nrcls=1", CINZA),
        ("first_dev result=1 devind=27", CINZA),
        ("rtl8169: probe: visivel devind=27 14e4:1687", BRANCO),
        ("rtl8169: probe: sem placa Realtek suportada (ver visiveis)", VERM),
        ("=> 14e4:1687 = Broadcom BCM5762 (NetXtreme) -> driver NOVO", OURO),
    ]),
    ("2. ENSAIO qwin-s59g (QEMU, perfil do HP, NIC e1000)", [
        ("rede: driver rtl8169 (1/5)", BRANCO),
        ("rede: DL_CONF nao fechou (driver sem placa)", CINZA),
        ("rede: driver bcm5762 (2/5)", BRANCO),
        ("rede: DL_CONF nao fechou (driver sem placa)", CINZA),
        ("rede: driver e1000 (3/5)", BRANCO),
        ("rede: ip=10.0.2.15 driver=e1000; a verificar a internet", BRANCO),
        ("rede: CONFIGURADO ip=10.0.2.15 internet=internet", TITULO),
        ("log: DL_CONF: o driver bcm5762 respondeu ENXIO (sem placa) em 1s", OURO),
        ("log: DRIVER-FALHOU driver=bcm5762 (dl falhou, exit=0)", CINZA),
        ("log: RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=OK", CINZA),
    ]),
    ("3. RASTO /var/run/girotron-bcm5762.log (criado pelo netinit, chmod 666)", [
        ("bcm5762: init: comecei (instance=0)", BRANCO),
        ("bcm5762: init_buf: 151552 bytes contiguos em 0x26a60000", BRANCO),
        ("bcm5762: init: buffers prontos; a anunciar", BRANCO),
        ("bcm5762: init: anunciado (drv.net.<label>)", BRANCO),
        ("bcm5762: probe: visivel devind=2 8086:100e", BRANCO),
        ("bcm5762: probe: sem Broadcom BCM5762 (ver visiveis)", VERM),
        ("bcm5762: DL_CONF recebido (first_time=0)", BRANCO),
        ("bcm5762: DL_CONF -> ENXIO (seen=0)", VERM),
    ]),
    ("4. CORRECCOES APANHADAS NOS ENSAIOS (S59)", [
        ("pm_cap=0: o tg3 escrevia no PCI_COMMAND (offset 4) e limpava IO|MEM", BRANCO),
        ("  -> tp->pm_cap = bcm_find_cap(tp->pdev, 0x01) antes do tg3_get_invariants", CINZA),
        ("qwin-s59f: rasto: open /var/run/girotron-bcm5762.log falhou", BRANCO),
        ("  (errno=13 uid=12); alternativa /tmp/... fd=-1", OURO),
        ("  -> os servicos do MINIX correm como SERVICE_LOGIN (uid 12) e o", CINZA),
        ("     /var/run e o /tmp sao 0755 do root: o open(O_CREAT) da' EACCES.", CINZA),
        ("  -> preparar_rasto(): o netinit cria os 3 ficheiros e faz chmod 666", TITULO),
        ("     antes do `service up` (foi o que fez o rasto aparecer).", CINZA),
        ("qwin-s59f: 'Ho\u00f8\u00ff\u00ef\u00f98 bcm5762: init: buffers prontos' (lixo na linha)", BRANCO),
        ("  -> o '\\n' caia por cima do NUL do vsnprintf: buf[n] = '\\0'", TITULO),
    ]),
]

RODAPE = [
    "Entregavel S59  sha256 %s" % SHA,
    "imagem: girotron-15b-llama2-final-menu7-model.img (S58 em .img.s58-bak)",
    "service/bcm5762 (108106 B, 7d52b6a3...) + etc/system.conf.d/bcm5762 + etc/girotron-netinit (52208 B)",
    "testes: test_girotron_s59_bcm5762.py (19 OK) / discover 299 (2 falhas pre-existentes) / scan64img: 0 ELF 64 bits",
    "diario: _tools/S44-DIAGNOSTICO-REDE.md sec. 25",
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
    d.text((28, topo), "S59 (2026-12-26) -- driver Broadcom BCM5762 (tg3) para o HP",
           font=f_tit, fill=TITULO)
    d.text((28, topo + 36),
           "service/bcm5762: nucleo tg3 do iPXE + ligacao libnetdriver + ASIC 5762 "
           "(GEN2_PRODID_ASICREV, 57765_PLUS, PHY 0x85803780)", font=f_txt, fill=CINZA)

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
