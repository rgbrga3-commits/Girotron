# Arranca uma imagem GiroTron no QEMU do Windows com o perfil do alvo
# (q35, Opteron_G5 sem AVX/FMA, ati-vga, NIC e1000, pci-ohci+kbd+rato).
# Uso: tmp-qwin-any.ps1 <img> <outDir> <ser.txt> <pcap> <monitorPort>
param([string]$img, [string]$outDir, [string]$serName = 'ser.txt',
      [string]$pcapName = 'net.pcap', [int]$port = 5601, [int]$smp = 4)
Remove-Item "$outDir\$serName", "$outDir\$pcapName", "$outDir\qemu.err" -ErrorAction SilentlyContinue
$q = 'C:\Program Files\qemu\qemu-system-i386.exe'
$imgf = $img.Replace('\', '/')
$serf = "$outDir\$serName".Replace('\', '/')
$pcapf = "$outDir\$pcapName".Replace('\', '/')
$a = @('-name', 'GiroTronWin', '-machine', 'q35', '-m', '1024M', '-smp', "$smp",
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
    '-monitor', "tcp:127.0.0.1:$port,server=on,wait=off",
    '-no-shutdown')
$p = Start-Process -FilePath $q -ArgumentList $a -WindowStyle Hidden -PassThru -RedirectStandardError "$outDir\qemu.err"
$p.Id | Set-Content "$outDir\qemu.pid"
"qemu pid $($p.Id) monitor $port"
