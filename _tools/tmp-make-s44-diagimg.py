#!/usr/bin/env python3
"""Monta uma imagem de ENSAIO (S44) com diagnostico da rede no serial.

Copia a imagem entregavel e substitui usr/etc/rc.local por uma versao com um
bloco extra: espera pelo /var/run/girotron.desktop.ready e corre os passos de
diagnostico.  NAO toca na imagem entregavel.

Usa o ethprobe (compilado em /root/minix-src/minix/commands/ethprobe) no lugar
de usr/bin/ps (que nesta imagem nao serve sem procfs).
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "_tools"
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s44-diag.img"

BLOCK = r"""
    # ENSAIO S44P (2026-12-22): o rasto do e1000 vai para a porta 0xE9
    # (isa-debugcon do QEMU -> /tmp/s44.dbg no host).  O S44O mostrou que o
    # ethprobe como servico morre no arranque (RS devolve 215 = EDEADEPT) e
    # que, depois disso, o serial do rc.local deixa de escrever -- por isso
    # este ensaio usa so' o driver verdadeiro e um canal que nao depende do
    # VFS/tty/RS: se o sistema pendurar, o /tmp/s44.dbg diz onde parou.
    (
        # S44S: esperar que o rc.local acabe o arranque do PCI. No S44R o
        # bloco correu a meio do boot do PCI: o RS ficou preso no pci_set_acl
        # do e1000 (pci ainda nao up) e todos os `service up` deram 124
        # (timeout) -- o ensaio nao provou nada. O lock so' sai no fim de
        # girotron_prepare_pci.
        s44pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s44pci" -lt 120 ]; do
            sleep 1
            s44pci=$((s44pci + 1))
        done
        s44w=0
        while [ ! -f /var/run/girotron.desktop.ready ] &&
                [ "$s44w" -lt 90 ]; do
            sleep 2
            s44w=$((s44w + 1))
        done
        sleep 5
        exec >>/dev/tty00 2>&1
        printf '\n===== S44S DIAG %s =====\n' "$(date)"
        b44() {
            b44_lim=$1
            shift
            rm -f /tmp/s44.st
            ( "$@" ; echo "$?" >/tmp/s44.st ) &
            b44_pid=$!
            b44_i=0
            while [ "$b44_i" -lt "$b44_lim" ]; do
                [ -s /tmp/s44.st ] && break
                sleep 1
                b44_i=$((b44_i + 1))
            done
            b44_r=124
            [ -s /tmp/s44.st ] && b44_r=$(/bin/cat /tmp/s44.st)
            [ "$b44_r" = "124" ] && kill -KILL "$b44_pid" 2>/dev/null
            rm -f /tmp/s44.st
            printf 'S44 ret[%s]=%s\n' "$*" "$b44_r"
        }
        printf -- '--- e1000 up ---\n'
        b44 10 /bin/service -c up /service/e1000 -args instance=0
        printf 'eth0 e1000 0 { default; };\n' >/etc/inet.conf
        printf -- '--- inet up ---\n'
        b44 10 /bin/service -c up /service/inet -dev /dev/ip
        sleep 3
        printf -- '--- dhcpd -d3 (12 s) ---\n'
        /usr/bin/dhcpd -d3 >/tmp/s44.dhcp 2>&1 &
        sleep 12
        printf -- '--- saida do dhcpd ---\n'
        b44 6 /bin/cat /tmp/s44.dhcp
        printf -- '===== S44P FIM =====\n'
    ) &
"""


def main():
    text = SOURCE_RC.read_text()
    # S44N: o bloco entra logo depois do `launch_desktop &` (por volta da
    # linha 1046 do rc.local) e nao no fim do case: o fim do rc.local fica
    # preso em `wait "$usb_startup_pid"` (o worker do boot-log USB espera
    # 20 min por um pendrive que nao existe) e o diagnostico nunca corria
    # (S44N: 18 min de serial sem uma unica linha depois de
    # "HDC startup worker exited (239)").
    anchor = (
        '    if [ "$girotron_vga_ui" = "yes" ]; then\n'
        '        boot_status "GiroTron: interface reduzida em VGA texto; VBE desativado"\n'
        '    else\n'
        '        launch_desktop &\n'
        '    fi\n'
    )
    index = text.find(anchor)
    if index < 0:
        print("nao encontrei o arranque do desktop no rc.local", file=sys.stderr)
        return 1
    index += len(anchor)
    patched = text[:index] + BLOCK + text[index:]
    rc = Path("/tmp/rc-s44.local")
    rc.write_text(patched)
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    steps = [
        ["python3", str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), "/tmp/s44-root.mfs"],
        ["python3", str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         "/tmp/s44-root.mfs", "usr/etc/rc.local", str(rc),
         "/tmp/s44-root2.mfs"],
        ["python3", str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         "/tmp/s44-root2.mfs", "usr/bin/ps",
         "/root/minix-src/obj/destdir.girotron/usr/bin/ethprobe",
         "/tmp/s44-root3.mfs"],
        # S44T: drivers reconstruidos na ARVORE DA IMAGEM
        # (/root/minix-nonpae-fix-ps2, objdir /root/obj.i386-nonpae, phys_bytes
        # 32 bits).  Os do /root/minix-src tem phys_bytes 64 bits e o VM da
        # imagem le' val_len=0 -> vm_map_phys EINVAL (-22) -> panic no probe.
        ["python3", str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         "/tmp/s44-root3.mfs", "service/e1000",
         "/root/obj.i386-nonpae/minix/drivers/net/e1000/e1000",
         "/tmp/s44-root4.mfs"],
        ["python3", str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         "/tmp/s44-root4.mfs", "service/rtl8169",
         "/root/obj.i386-nonpae/minix/drivers/net/rtl8169/rtl8169",
         "/tmp/s44-root5.mfs"],
        # S44N: o ethprobe (usr/bin/ps) passa a poder correr como SERVICO
        # (service -c up /usr/bin/ps): o service procura a configuracao em
        # /etc/system.conf.d/<nome-do-binario>, logo "ps".
        ["python3", str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         "/tmp/s44-root5.mfs", "etc/system.conf.d/ps",
         str(TOOLS / "tmp-s44-ethprobe.conf"), "/tmp/s44-root6.mfs", "644"],
        # S44R: a configuracao do e1000 ganha `io e9:1` (canal isa-debugcon).
        # Sem linhas `io` o RS poe CHECK_IO_PORT com zero faixas e o kernel
        # recusa todo o sys_devio -- era por isso que o rasto 0xE9 do S44P
        # ficava vazio.
        ["python3", str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         "/tmp/s44-root6.mfs", "etc/system.conf.d/e1000",
         str(TOOLS / "tmp-s44-e1000-io.conf"), "/tmp/s44-root7.mfs"],
        ["python3", str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), "/tmp/s44-root7.mfs", str(OUT)],
    ]
    for step in steps:
        print(">", " ".join(step[1:3]))
        result = subprocess.run(step, capture_output=True, text=True)
        if result.returncode != 0:
            print(result.stdout, result.stderr, file=sys.stderr)
            return result.returncode
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
