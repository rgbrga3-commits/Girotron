# S48b (2026-12-24): QEMU do Windows com a imagem de ensaio S48 (netinit +
# rtl8169 novos).  Igual ao Test-GiroTron-WinQemu.ps1, mas SEM parar no
# "device enumeration completed": fica ate' aparecer "===== S48 FIM =====" no
# serial (o bloco de diagnostico do rc.local) ou ate' ao tecto.
param(
    [string]$Image = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\downloads\tmp-s48-netdiag.img',
    [string]$OutDir = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tmp-s48\qwin-diag2b',
    [int]$Seconds = 720,
    [int]$Port = 5622
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$ser = Join-Path $OutDir 'ser.txt'
$pcap = Join-Path $OutDir 'net.pcap'
$err = Join-Path $OutDir 'qemu.err'
$ppm = Join-Path $OutDir 'shot.ppm'
Remove-Item $ser, $pcap, $err, $ppm -ErrorAction SilentlyContinue
$q = 'C:\Program Files\qemu\qemu-system-i386.exe'
$imgf = $Image.Replace('\', '/'); $serf = $ser.Replace('\', '/')
$pcapf = $pcap.Replace('\', '/')
$a = @('-name', 'GiroTronS48b', '-machine', 'q35', '-m', '1024M', '-smp', '1',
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
        if ($t -and $t.Contains('===== S48 FIM =====')) { break }
    }
}
if (Test-Path $ser) {
    "serial: $((Get-Item $ser).Length) bytes"
    (Get-Content $ser -Raw).Contains('===== S48 FIM =====')
}
try {
    $c = New-Object System.Net.Sockets.TcpClient('127.0.0.1', $Port)
    $st = $c.GetStream(); $w = New-Object System.IO.StreamWriter($st)
    $w.AutoFlush = $true
    Start-Sleep -Milliseconds 400
    $w.WriteLine("screendump $($ppm.Replace('\', '/'))")
    Start-Sleep -Seconds 2
    $c.Close()
} catch { "screendump: $($_.Exception.Message)" }
Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
"qemu parado"
