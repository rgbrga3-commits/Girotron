# QEMU com o perfil do HP EliteDesk 705 G1

O alvo do projecto é um **HP EliteDesk 705 G1** (BIOS de 2014, APU AMD, Radeon
R7, Broadcom BCM5762). O QEMU não emula esse hardware; emula-se o que dá para
emular e **regista-se sempre o que não é emulado**.

## Perfil usado nos ensaios (S61)

`_tools/tmp-s61/run-qemu.ps1` (Windows, `qemu-system-i386.exe` de
`C:\Program Files\qemu\`):

```powershell
qemu-system-i386.exe `
  -name GiroTronS61 -machine q35 -m 1024M -smp 1 `
  -vga none -device ati-vga `
  -cpu Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save `
  -drive file=<imagem.img>,format=raw,if=ide,index=0,snapshot=on `
  -netdev user,id=n0 -device e1000,netdev=n0,mac=52:54:00:12:34:56 `
  -object filter-dump,id=fdump,netdev=n0,file=net.pcap `
  -boot order=c,menu=off -accel tcg `
  -device pci-ohci,id=ohci -device usb-kbd -device usb-mouse `
  -display none `
  -chardev file,id=ser0,path=ser.txt -serial chardev:ser0 `
  -monitor tcp:127.0.0.1:5631,server=on,wait=off -no-shutdown
```

Notas:

* **`-smp 1`** nos ensaios de rede: com `-smp 4` o QEMU 11.1 ficava preso no
  VBE (o SMP do kernel está validado noutras corridas).
* **`-cpu Opteron_G5` sem AVX/FMA**: o APU do HP é anterior ao AVX; o
  `dispatch.c` do MINIXAI escolhe então os kernels **escalares**.
* **`-display none` + `-serial file`** nos ensaios automáticos; para a regra
  de «QEMU visível» usar `--display sdl` com o título
  `Computador: HP EliteDesk 705 G1, BIOS de 2014 e Radeon R7`.
* **`snapshot=on`**: a imagem nunca é alterada pelo ensaio.
* **`filter-dump`**: captura o tráfego (DHCP, ICMP) para `net.pcap`.

## O que o QEMU não emula

| Hardware do HP | No QEMU | Consequência |
|---|---|---|
| BIOS HP de 2014 | SeaBIOS (q35) | Menu 1..7 e VBE são os do monitor do GiroTron; o resto do BIOS é diferente. |
| APU AMD + FCH | `Opteron_G5` + ICH9 | `at_wini`/`ahci` e `hdaudio` vêem outro controlador. |
| Radeon R7 | `ati-vga` | Sem aceleração; o framebuffer é VBE linear. |
| Broadcom BCM5762 `14e4:1687` | NIC `e1000` (`8086:100e`) | O `bcm5762` responde sempre `ENXIO` no QEMU (`probe: visivel devind=2 8086:100e`). **A placa real só se valida no HP.** |
| RTC/relógio | RTC do QEMU | O desktop usa o batimento de `select()`, não `time()`. |

## Ensaio de rede (S61) — como repetir

1. `python3 _tools/tmp-s61-img.py --netdiag` → gera
   `_tools/downloads/tmp-s61-netdiag.img` (imagem S61 com o `rc.local`
   de ensaio que define `GIROTRON_NET_TEST=1` e corre o `inet`/`rede`).
2. `powershell -File _tools/tmp-s61/run-qemu.ps1` → arranca em segundo plano.
3. Ao fim de ~90 s: `_tools/tmp-s61/qwin-s61/ser.txt` tem o serial completo
   (`rede: driver e1000 activo`, `rede: ip=10.0.2.15 …`).
4. `python3 _tools/tmp-s61/prova.py` → cartão de prova
   `_tools/tmp-s61/S61-driver-verificado.png`.

Resultado esperado (resumo):

```
rede: driver rtl8169 (1/5) ... DL_CONF nao fechou (driver sem placa)
rede: driver bcm5762 (2/5) ... DL_CONF nao fechou (driver sem placa)
rede: driver e1000 (3/5) ... rede: dhcp ... ip=10.0.2.15 driver=e1000
rede: CONFIGURADO ip=10.0.2.15 internet=internet (tardia)
```

## Outros scripts de QEMU no repositório

`_tools/Run-GiroTron-QEMU-Image.py`, `_tools/Run-GiroTron-Visible-BootMenu.py`,
`_tools/Run-GiroTron-WSL-QEMU.sh`, `_tools/Run-GiroTron-WSL-Boot-Test.sh`,
`_tools/Run-GiroTron-WSL-Live-Test.sh`, `_tools/Smoke-GiroTron-Visible.py`,
`_tools/Check-GiroTron-Qemu-Screen.py`. Os ensaios mais recentes (por sessão)
estão em `_tools/tmp-s45` … `_tools/tmp-s61`.
