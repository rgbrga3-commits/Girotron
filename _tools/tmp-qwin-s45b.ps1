# S45 (2026-12-23): arranca a IMAGEM ENTREGAVEL no QEMU do Windows com o perfil
# do alvo e -smp 1 (o 4 vCPU sob TCG sem WHPX nao passa do VBE). Serial e erro
# para _tools/tmp-s45/. Serve so' para ver se o serial diz alguma coisa.
$T = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools'
$img = "$T\downloads\girotron-15b-llama2-final-menu7-model.img"
$d = "$T\tmp-s45"
$ser = "$d\qwin-ser.txt"; $pcap = "$d\qwin.pcap"; $err = "$d\qwin.err"
Remove-Item $ser, $pcap, $err -ErrorAction SilentlyContinue
$q = 'C:\Program Files\qemu\qemu-system-i386.exe'
$imgf = $img.Replace('\', '/'); $serf = $ser.Replace('\', '/')
$pcapf = $pcap.Replace('\', '/')
$a = @('-name', 'GiroTronS45b', '-machine', 'q35', '-m', '1024M', '-smp', '1',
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
    '-monitor', 'tcp:127.0.0.1:5612,server=on,wait=off',
    '-no-shutdown')
$p = Start-Process -FilePath $q -ArgumentList $a -WindowStyle Hidden -PassThru -RedirectStandardError $err
$p.Id | Set-Content "$d\qwin.pid"
"qwin pid $($p.Id)"
