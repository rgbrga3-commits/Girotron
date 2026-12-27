#!/usr/bin/env python3
"""S60 (2026-12-27): cartao de prova -- a rede do HP presa em "A-LIGAR ... (2/5)".

Quatro paineis:
  1. a sonda do HP (27-12 09:19, imagem S59): o girotron-net.log que mostra o
     `inet` a nao subir e o log a acabar em `derrubar bcm5762`;
  2. o ponto do erro: o EINVAL transitorio do VFS (getpwnam), a morte do `sh`
     do netinit (pid 829 fora do `procs` do vigia) e o lock que ficou;
  3. as correccoes S60 (so' o etc/girotron-netinit): guardiao do lock,
     tentativas no `service up` e no `inet`, filtro do EINVAL no log;
  4. o ensaio qwin-s60 no QEMU (perfil do HP, NIC e1000): o netinit novo da'
     DHCP + internet=internet.

Uso: python prova.py [saida.png]
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

TOOLS = Path(__file__).resolve().parent.parent
OUT = TOOLS / "tmp-s60/S60-rede-lock.png"
SHA = "09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192"

FUNDO = (14, 18, 24)
PAINEL = (22, 28, 36)
TITULO = (126, 226, 126)
OURO = (240, 200, 90)
BRANCO = (226, 232, 240)
CINZA = (140, 152, 168)
VERM = (240, 120, 120)

PAINEIS = [
    ("1. SONDA DO HP 27-12 09:19 (imagem S59) -- /var/run/girotron-net.log", [
        ("up bcm5762: /bin/service up /service/bcm5762 ... exit=1", BRANCO),
        ("service: fatal error: no passwd file entry for 'service'", VERM),
        ("up bcm5762: 2.a tentativa com -c (RSS_COPY)", CINZA),
        ("driver bcm5762: exit=0 (com -c) / anunciou-se", CINZA),
        ("inet.conf: eth0 bcm5762 0 { default; };", CINZA),
        ("cannot create /tmp/girotron-bounded.829: error 22", VERM),
        ("INET-TENTATIVA 1/3 falhou (exit=125) com bcm5762", BRANCO),
        ("INET-TENTATIVA 2/3 falhou (exit=1) com bcm5762", BRANCO),
        ("INET-TENTATIVA 3/3 falhou (exit=1) com bcm5762", BRANCO),
        ("INET-FALHOU: o inet nao subiu com bcm5762 (3 tentativas)", VERM),
        ("candidato bcm5762: o inet falhou (tentativa 1/2); repetir", CINZA),
        ("derrubar bcm5762: service down bcm5762_0 exit=0   <- FIM do log (09:17:29)", OURO),
    ]),
    ("2. O PONTO DO ERRO", [
        ("getpwnam(\"service\") = NULL (commands/service/parse.c:1082)", BRANCO),
        ("  = o open/read do /etc/passwd leva o EINVAL transitorio do VFS", CINZA),
        ("  (vfs/utility.c fetch_name -> sys_datacopy_wrapper -> VM handlemem)", CINZA),
        ("=> o service sai depressa (exit=1) e SEM lancar nada:", OURO),
        ("   as 3 tentativas do inet gastam-se em ~2 s -> INET-FALHOU", CINZA),
        ("   o candidato repete, derruba o bcm5762 e o `sh` do netinit", CINZA),
        ("   (pid 829) DESAPARECE -- o `procs` do vigia tem 39 e nao o 829", VERM),
        ("   sem trap -> /var/run/girotron-net.lock fica para tras", VERM),
        ("   net_activate(): access(lock)==0 -> return -> TODOS os rede recusados", VERM),
        ("estado preso: A-LIGAR driver bcm5762 (2/5)  <- o que o ping mostrava", OURO),
        ("e o rasto do bcm5762 NAO tem `DL_CONF recebido`: o inet nunca subiu", BRANCO),
    ]),
    ("3. CORRECCOES S60 (so' o etc/girotron-netinit, 56288 B)", [
        ("guardiao: filho vigia o pid do netinit (kill -0, sleep 2)", TITULO),
        ("  se o netinit morrer sem trap: rmdir do lock, apaga o pid e publica", CINZA),
        ("  'A-LIGAR? netinit (pid N) morreu sem terminar; ver ...'", CINZA),
        ("try_driver: ate' 4 tentativas de `service up` (1.a sem -c, 1 s)", TITULO),
        ("inet_apontar: 6 tentativas com 2 s + `inet_nosso` (16 = ja' e' nosso)", TITULO),
        ("mensagens_rede: + pagefault / VM: / sem memoria / getpwnam / Invalid", TITULO),
        ("(o filtro apanhou `VM: pagefault: SIGSEGV 5 bad addr 0x0` no ensaio)", CINZA),
    ]),
    ("4. ENSAIO qwin-s60 (QEMU, perfil do HP, NIC e1000)", [
        ("rede: driver rtl8169 (1/5) -> DL_CONF nao fechou (driver sem placa)", BRANCO),
        ("rede: driver bcm5762 (2/5) -> DL_CONF nao fechou (driver sem placa)", BRANCO),
        ("rede: driver e1000 (3/5) -> dhcp -> ip=10.0.2.15", BRANCO),
        ("rede: CONFIGURADO ip=10.0.2.15 internet=internet (tardia)", TITULO),
        ("log: DL_CONF: o driver bcm5762 respondeu ENXIO (sem placa) em 1s", OURO),
        ("log: RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=OK", CINZA),
        ("log: conectividade tardia: 8.8.8.8 respondeu ao fim de 5 s", CINZA),
        ("ping gw rc=0   ping publico rc=0   (77 s de netinit no QEMU)", CINZA),
        ("estado final: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet", TITULO),
    ]),
]

RODAPE = [
    "Entregavel S60  sha256 %s" % SHA,
    "imagem: girotron-15b-llama2-final-menu7-model.img (S59 em .img.s59-bak, 8c29a8e7...)",
    "etc/girotron-netinit 56288 B sha256 aa38facb...; service/bcm5762 108106 B (S59, intacto)",
    "testes: test_girotron_netinit.py 30 OK (2 novos S60) / discover 307 (2 falhas pre-existentes)",
    "scan64 da RAM-root: OK (nenhum ELF 64 bits) / ensaio: _tools/tmp-s60/qwin-s60/ser.txt",
    "diario: _tools/S44-DIAGNOSTICO-REDE.md sec. 26",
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
           "S60 (2026-12-27) -- porque a rede do HP ficava em A-LIGAR (2/5)",
           font=f_tit, fill=TITULO)
    d.text((28, topo + 36),
           "o `inet` nao subia (EINVAL transitorio do VFS no getpwnam) e o `sh` do "
           "netinit morria com o lock na mao: o desktop recusava todos os `rede`",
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
