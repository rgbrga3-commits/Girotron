# S53b (2026-12-25): QEMU com a imagem tmp-s54d-diag.img (bissecta o
# `denied request 53` entre `service down inet` e `service down <driver>_0`).
param(
    [string]$Image = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\downloads\tmp-s54d-diag.img',
    [string]$OutDir = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tmp-s53\qwin-s54diag',
    [int]$Seconds = 900,
    [int]$Port = 5631
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$ser = Join-Path $OutDir 'ser.txt'
$pcap = Join-Path $OutDir 'net.pcap'
$err = Join-Path $OutDir 'qemu.err'
Remove-Item $ser, $pcap, $err -ErrorAction SilentlyContinue
$q = 'C:\Program Files\qemu\qemu-system-i386.exe'
$imgf = $Image.Replace('\', '/'); $serf = $ser.Replace('\', '/')
$pcapf = $pcap.Replace('\', '/')
$a = @('-name', 'GiroTronS54diag', '-machine', 'q35', '-m', '1024M', '-smp', '1',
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
"qemu pid $($p.Id) monitor tcp:$Port"
$deadline = (Get-Date).AddSeconds($Seconds)
while ((Get-Date) -lt $deadline -and -not $p.HasExited) {
    Start-Sleep -Seconds 5
    if (Test-Path $ser) {
        $t = Get-Content $ser -Raw -ErrorAction SilentlyContinue
        if ($t -and $t.Contains('===== S54 FIM =====')) { break }
    }
}
if (Test-Path $ser) {
    "serial: $((Get-Item $ser).Length) bytes"
    (Get-Content $ser -Raw).Contains('===== S54 FIM =====')
}
Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
"qemu parado"


