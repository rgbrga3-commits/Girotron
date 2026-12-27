# S56 (2026-12-25): QEMU do Windows com a imagem de ensaio S56.
# Perfil do alvo (HP EliteDesk 705 G1): q35, Opteron_G5 sem AVX/FMA, ati-vga,
# NIC e1000, OHCI + teclado/rato USB, -smp 1 (com -smp 4 o QEMU 11.1 fica no VBE).
# Arranca o QEMU em segundo plano e sai (quem chama faz o poll do serial).
param(
    [string]$Image = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\downloads\tmp-s56-netdiag.img',
    [string]$OutDir = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tmp-s56\qwin-s56',
    [int]$Port = 5626
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$ser = Join-Path $OutDir 'ser.txt'
$pcap = Join-Path $OutDir 'net.pcap'
$err = Join-Path $OutDir 'qemu.err'
Remove-Item $ser, $pcap, $err -ErrorAction SilentlyContinue
Get-Process qemu-system-i386 -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 2
$q = 'C:\Program Files\qemu\qemu-system-i386.exe'
$imgf = $Image.Replace('\', '/'); $serf = $ser.Replace('\', '/')
$pcapf = $pcap.Replace('\', '/')
$a = @('-name', 'GiroTronS56', '-machine', 'q35', '-m', '1024M', '-smp', '1',
    '-vga', 'none', '-device', 'ati-vga',
    '-cpu', 'Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save',
    '-drive', "file=$imgf,format=raw,if=ide,index=0,snapshot=on",
    '-netdev', 'user,id=n0', '-device', 'e1000,netdev=n0,mac=52:54:00:12:34:56',
    '-object', "filter-dump,id=fdump,netdev=n0,file=$pcapf",
    '-boot', 'order=c,menu=off', '-accel', 'tcg',
    '-device', 'pci-ohci,id=ohci', '-device', 'usb-kbd', '-device', 'usb-mouse',
    '-display', 'none',
    '-chardev', "file,id=ser0,path=$serf",
    '-serial', 'chardev:ser0',
    '-monitor', "tcp:127.0.0.1:$Port,server=on,wait=off",
    '-no-shutdown')
$p = Start-Process -FilePath $q -ArgumentList $a -WindowStyle Hidden -PassThru -RedirectStandardError $err
"qemu pid $($p.Id) monitor tcp:$Port serial $ser"
