# Test-GiroTron-WinQemu.ps1 -- arranque de uma imagem GiroTron no QEMU do
# Windows, SEM WSL (2026-12-23, S45).
#
# Porque existe: o WSL deste PC avariou (wsl.exe 0xC0000409) e o QEMU 11.1 do
# Windows com o perfil do alvo (q35, Opteron_G5 sem AVX/FMA, ati-vga, e1000,
# pci-ohci+kbd+rato) e -smp 4 ficava no VBE / micro_delay. Com -smp 1 ARRANCA
# ate' ao desktop -- foi assim que a "blindagem USB" foi validada (serial com
# "blindagem USB: usbd aguardou o disco" e screendump do protetor de ecra').
#
# Uso:
#   powershell -File Test-GiroTron-WinQemu.ps1 [-Image <img>] [-OutDir <dir>]
#              [-Seconds 240] [-Port 5620] [-KeepRunning]
param(
    [string]$Image = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\downloads\girotron-15b-llama2-final-menu7-model.img',
    [string]$OutDir = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tmp-qwin',
    [int]$Seconds = 240,
    [int]$Port = 5620,
    [switch]$KeepRunning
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
$a = @('-name', 'GiroTronWinQemu', '-machine', 'q35', '-m', '1024M', '-smp', '1',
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
$marks = @('GiroTron: rc.local started', 'drivers de disco ativos',
           'blindagem USB', 'ensuring USB device manager',
           'device enumeration completed', 'iniciando input: ativo')
$seen = @{}
while ((Get-Date) -lt $deadline -and -not $p.HasExited) {
    Start-Sleep -Seconds 5
    if (Test-Path $ser) {
        $t = Get-Content $ser -Raw -ErrorAction SilentlyContinue
        if ($t) {
            foreach ($m in $marks) {
                if (-not $seen.ContainsKey($m) -and $t.Contains($m)) {
                    $seen[$m] = $true
                    "  + $(Get-Date -Format HH:mm:ss) $m"
                }
            }
            if ($t.Contains('device enumeration completed')) { break }
        }
    }
}
# screendump pelo monitor (o mesmo que o tmp-s45-shot.py)
try {
    $c = New-Object System.Net.Sockets.TcpClient('127.0.0.1', $Port)
    $st = $c.GetStream(); $w = New-Object System.IO.StreamWriter($st)
    $w.AutoFlush = $true
    Start-Sleep -Milliseconds 400
    $w.WriteLine("screendump $($ppm.Replace('\', '/'))")
    Start-Sleep -Seconds 2
    $c.Close()
} catch { "screendump: $($_.Exception.Message)" }
if (-not $KeepRunning) {
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    "qemu parado"
} else {
    $p.Id | Set-Content (Join-Path $OutDir 'qemu.pid')
}
if (Test-Path $ser) {
    $pat = 'blindagem|drivers de disco|ahci ativo|at_wini: ativo|usbd|input: ativo|kbdmux|SEM-|A-LIGAR|CONFIGURADO'
    $lines = Get-Content $ser -Encoding UTF8 | Select-String -Pattern $pat
    $lines | ForEach-Object { $_.Line } | Set-Content (Join-Path $OutDir 'resumo.txt')
    "serial: $((Get-Item $ser).Length) bytes; resumo.txt escrito"
}
