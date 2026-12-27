#!/usr/bin/env python3
"""S54 (2026-12-25): imagens com o `inet` novo (GT-S54: sem panic/assert no
DL_CONF em limbo -- ver _tools/tmp-s54-inet-panic-patch.py).

Uso:
    python tmp-s54-img.py --test   -> downloads/tmp-s54d-test.img
        imagem de ENSAIO: rc.local da base + bloco controlado (igual ao S53d:
        so' o driver, depois inet + hostaddr pendurado SEM kill) e o
        /service/inet novo.  Tem de dar `denied=0` nas duas fases.
    python tmp-s54-img.py --final  -> downloads/girotron-15b-llama2-final-menu7-model.img
        a ENTREGAVEL: o mesmo /service/inet novo, rc.local do repositorio (sem
        bloco de ensaio).  Faz copia .img.s53-bak antes de escrever.
"""
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
INET = TOOLS / "tmp-s54/inet"
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
TMP = TOOLS / "tmp-s54"
TMP.mkdir(exist_ok=True)
TEST_IMG = TOOLS / "downloads/tmp-s54d-test.img"

CONT = "$(grep -c 'denied request 53' /var/log/messages 2>/dev/null)"

BLOCK = r"""
    # ENSAIO S54d (2026-12-25): o mesmo ensaio controlado do S53d, agora com o
    # /service/inet novo (GT-S54: sem panic/assert com o DL_CONF em limbo).
    # (1) so' o driver rtl8169; (2) inet + hostaddr pendurado SEM kill.
    # Tem de dar denied=0 nas duas fases.
    (
        s54pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s54pci" -lt 150 ]; do
            sleep 1
            s54pci=$((s54pci + 1))
        done
        s54w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s54w" -lt 120 ]; do
            sleep 2
            s54w=$((s54w + 1))
        done
        sleep 60
        exec >>/dev/tty00 2>&1
        printf '\n===== S54D %s =====\n' "$(date)"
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
        /usr/bin/hostaddr -e -E /dev/eth0 >/tmp/s54d-probe.log 2>&1 &
        s54d_pp=$!
        echo "hostaddr pid=$s54d_pp"
        s54d_i=0
        while [ "$s54d_i" -lt 20 ]; do
            sleep 1
            s54d_i=$((s54d_i + 1))
            printf 'D) t=%s %s denied=%s\n' "$s54d_i" "$(date)" "__CONT__"
        done
        if kill -0 "$s54d_pp" 2>/dev/null; then
            echo "hostaddr continua vivo (pendurado no ioctl)"
        else
            echo "hostaddr ja' saiu"
        fi
        printf -- '--- F) messages: denied/panic/rtl8169 (ultimas 20) ---\n'
        grep -E 'denied|panic|rtl8169|GT-S54' /var/log/messages 2>&1 | tail -n 20
        printf -- '--- G) /var/run/inet-stdout.log (ultimas 40 linhas) ---\n'
        tail -n 40 /var/run/inet-stdout.log 2>&1
        printf -- '--- H) desktop log (ultimas 25 linhas) ---\n'
        tail -n 25 /var/run/girotron-desktop.log 2>&1
        printf '===== S54 FIM =====\n'
    ) &
"""


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def build(out, with_block, inet_path=None, extra=None):
    if inet_path is None:
        inet_path = INET
    if not inet_path.exists():
        print("FALTA o inet novo:", inet_path)
        return 1
    py = sys.executable
    r = [TMP / ("root%d.mfs" % i) for i in range(1, 6)]
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(r[0])],
    ]
    nxt = r[0]
    if with_block:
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
        rc = TMP / "rc-s54d.local"
        rc.write_bytes((rc_text[:index] + BLOCK.replace("__CONT__", CONT) +
                        rc_text[index:]).encode("utf-8"))
        print("rc.local de ensaio:", rc, rc.stat().st_size, "bytes")
        steps.append([py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"),
                      "--replace", str(nxt), "usr/etc/rc.local", str(rc), str(r[1])])
        nxt = r[1]
    steps.append([py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
                  str(nxt), "service/inet", str(inet_path), str(r[2])])
    nxt = r[2]
    if extra is not None:
        target, src = extra
        steps.append([py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"),
                      "--replace", str(nxt), target, str(src), str(r[3])])
        nxt = r[3]
    steps.append([py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
                  str(BASE), str(nxt), str(out)])
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem:", out, out.stat().st_size, "bytes")
    return 0


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "--test"
    if mode == "--test":
        return build(TEST_IMG, True)
    if mode == "--diag":
        return build(TOOLS / "downloads/tmp-s54d-diag.img", True,
                     TOOLS / "tmp-s54/inet-diag")
    if mode == "--diag2":
        return build(TOOLS / "downloads/tmp-s54e-diag.img", True,
                     TOOLS / "tmp-s54/inet-diag",
                     ("service/rtl8169", TOOLS / "tmp-s54/rtl8169-diag"))
    if mode == "--final":
        bak = BASE.with_suffix(".img.s53-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s54.img"
        code = build(out, False)
        if code != 0:
            return code
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s54-img.py --test | --final")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
