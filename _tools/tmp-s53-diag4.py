#!/usr/bin/env python3
"""S53d (2026-12-25): experiencia controlada do `denied request 53`.

O S53c provou: o denied (16:07:18) e' ANTES de `service down inet` (16:07:22)
e cai exactamente no segundo em que o `dl_conf_probe` faz
`kill -KILL hostaddr` (fim do tecto de 15 s).  Na altura o servico SEF que
pode chamar exit()/panic() e' o `inet` (o rtl8169 so' respondeu ENXIO e o
inet deixa o DL_CONF "em limbo": net/inet/mnx_eth.c:224-228).

Aqui faz-se por fases, SEM netinit, para isolar:
  1. so' o driver rtl8169 (sem inet) -- espera 6 s -- contagem de denied;
  2. sobe o inet (DL_CONF -> ENXIO) e o hostaddr fica pendurado SEM ser
     morto; amostra-se a contagem segundo a segundo durante 20 s.
Se a contagem subir entre (2) sem haver kill -> nao e' o kill: e' o inet (ou
algo que o DL_CONF ENXIO provoca nele).  Se ficar a 0 -> o trigger e' o kill
do hostaddr (e o que morre com ele).

So' imagem de ensaio.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s53d-diag.img"
TMP = TOOLS / "tmp-s53"
TMP.mkdir(exist_ok=True)

CONT = "$(grep -c 'denied request 53' /var/log/messages 2>/dev/null)"

BLOCK = r"""
    # ENSAIO S53d (2026-12-25): experiencia controlada do `denied request 53`,
    # sem netinit: (1) so' o driver rtl8169; (2) inet + hostaddr pendurado
    # (SEM kill) com amostragem da contagem segundo a segundo.
    (
        s53pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s53pci" -lt 150 ]; do
            sleep 1
            s53pci=$((s53pci + 1))
        done
        s53w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s53w" -lt 120 ]; do
            sleep 2
            s53w=$((s53w + 1))
        done
        sleep 60
        exec >>/dev/tty00 2>&1
        printf '\n===== S53D %s =====\n' "$(date)"
        printf 'A) denied no inicio: %s\n' "__CONT__"
        printf -- '--- 1) so o driver rtl8169 (sem inet) ---\n'
        /bin/service up /service/rtl8169 -label rtl8169_0 -args instance=0 -period 5HZ
        echo "up rtl8169 exit=$?"
        sleep 6
        printf 'B) denied com o driver sozinho: %s (%s)\n' "__CONT__" "$(date)"
        printf -- '--- 2) inet + hostaddr pendurado, SEM kill ---\n'
        printf 'eth0 rtl8169 0 { default; };\n' >/etc/inet.conf
        /bin/service up /service/inet -dev /dev/ip
        echo "up inet exit=$?"
        /usr/bin/hostaddr -e -E /dev/eth0 >/tmp/s53d-probe.log 2>&1 &
        s53d_pp=$!
        echo "hostaddr pid=$s53d_pp"
        s53d_i=0
        while [ "$s53d_i" -lt 20 ]; do
            sleep 1
            s53d_i=$((s53d_i + 1))
            printf 'D) t=%s %s denied=%s\n' "$s53d_i" "$(date)" "__CONT__"
        done
        if kill -0 "$s53d_pp" 2>/dev/null; then
            echo "hostaddr continua vivo (pendurado no ioctl)"
        else
            echo "hostaddr ja' saiu"
        fi
        printf -- '--- F) log do probe ---\n'
        /bin/cat /tmp/s53d-probe.log 2>&1
        printf -- '--- G) messages (ultimas 30) ---\n'
        tail -n 30 /var/log/messages 2>&1
        printf '===== S53D FIM =====\n'
    ) &
"""


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def main():
    rc_text = SOURCE_RC.read_text()
    anchor = (
        '    if [ "$girotron_vga_ui" = "yes" ]; then\n'
        '        boot_status "GiroTron: interface reduzida em VGA texto; VBE desativado"\n'
        '    else\n'
        '        launch_desktop &\n'
        '    fi\n'
    )
    index = rc_text.find(anchor)
    if index < 0:
        print("nao encontrei o arranque do desktop no rc.local", file=sys.stderr)
        return 1
    index += len(anchor)
    block = BLOCK.replace("__CONT__", CONT)
    rc = TMP / "rc-s53d.local"
    rc.write_bytes((rc_text[:index] + block + rc_text[index:]).encode("utf-8"))
    print("rc.local de ensaio:", rc, rc.stat().st_size, "bytes")

    py = sys.executable
    r = [TMP / ("droot%d.mfs" % i) for i in range(1, 4)]
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(r[0])],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(r[0]), "usr/etc/rc.local", str(rc), str(r[1])],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(r[1]), str(OUT)],
    ]
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
