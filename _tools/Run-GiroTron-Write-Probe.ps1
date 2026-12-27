# Corrida UHCI com pendrive gravavel + veredicto por SHA-256.
#   powershell -ExecutionPolicy Bypass -File _tools\Run-GiroTron-Write-Probe.ps1 -Image girotron-15b-fix6-20261122.img
param(
    [string]$Image = 'girotron-15b-fix6-20261122.img',
    [string]$Prefix = 'girotron-15b-fix6-uhci-write',
    [int]$MaxSeconds = 480,
    [int]$PostDesktop = 300
)
$ErrorActionPreference = 'Continue'
$root   = Split-Path -Parent $PSScriptRoot
$img    = Join-Path $root "_tools\downloads\$Image"
$stick  = Join-Path $root '_tools\test-results\girotron-usb-hdc-log-stick.img'
$out    = Join-Path $root "_tools\test-results\$Prefix.run.txt"

function Say([string]$message) {
    Add-Content -LiteralPath $out -Value ((Get-Date -Format 'HH:mm:ss') + ' ' + $message) -Encoding utf8
}

Set-Location -LiteralPath $root
'=== inicio ' + (Get-Date) | Set-Content -LiteralPath $out -Encoding utf8
Say ('imagem ' + $Image + ' ' + (Get-Item -LiteralPath $img).Length + ' bytes')
$before = (Get-FileHash -LiteralPath $stick -Algorithm SHA256).Hash
Say ('stick antes  ' + $before)

& python "$root\_tools\Run-GiroTron-QEMU-Image.py" --image $img `
    --prefix "_tools\test-results\$Prefix" `
    --usb-controller uhci --usb-hid none --ps2 `
    --usb-storage $stick --usb-storage-writable `
    --display sdl --shots --sendkeys-delay 1.5 `
    --wait-marker 'GiroTron Desktop: pronto' `
    --sendkeys 'sleep:150,esc,sleep:2,tab,sleep:1,tab,sleep:1,tab,sleep:1,tab,sleep:1,enter,sleep:8,enter,sleep:20' `
    --max-seconds $MaxSeconds --post-desktop-seconds $PostDesktop 2>&1 |
    Out-File -LiteralPath "$root\_tools\test-results\$Prefix.runner.txt" -Encoding utf8
Say ('runner terminou com codigo ' + $LASTEXITCODE)

$after = (Get-FileHash -LiteralPath $stick -Algorithm SHA256).Hash
Say ('stick depois ' + $after)
if ($before -eq $after) { Say 'VEREDICTO: SEM GRAVACAO' }
else { Say 'VEREDICTO: *** GRAVACAO DETETADA ***' }
Say '=== fim ' + (Get-Date)