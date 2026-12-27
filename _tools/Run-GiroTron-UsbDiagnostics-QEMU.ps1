# Corre a imagem 15b de diagnostico USB em QEMU e resume o que o devmand fez com
# o usbd e com o usb_storage. Responde aos passos 1-3 do diagnostico de
# 22/11/2026: (1) ver o log do devmand no serial, (2) ver o binding do
# usb_storage, (3) confirmar se o usbd arrancou.
#
# O rc (girotron_x86.rc) escreve no serial:
#   "GiroTron: USB host startup confirmed after Ns (drivers lancados=N)"
#   "GiroTron: USB host startup unconfirmed after 20s; dumping devmand log"
#   "GiroTron: devmand log (<etiqueta>; ultimas N linhas):"  + o log
#   "GiroTron: devmand '<marcador>' linhas=N"
#
# Uso:
#   powershell -File _tools\Run-GiroTron-UsbDiagnostics-QEMU.ps1
#   powershell -File _tools\Run-GiroTron-UsbDiagnostics-QEMU.ps1 -Controller ohci
#   powershell -File _tools\Run-GiroTron-UsbDiagnostics-QEMU.ps1 -Image <outra.img>
param(
    [string]$Image = "C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\downloads\girotron-15b-usb-diagnostics-20261122.img",
    [string]$Stick = "C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\test-results\girotron-usb-hdc-log-stick.img",
    [ValidateSet('uhci', 'ohci', 'ehci', 'xhci')][string]$Controller = 'uhci',
    [int]$PostDesktopSeconds = 260,
    [int]$MaxSeconds = 520
)

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$runner = Join-Path $project "_tools\Run-GiroTron-QEMU-Image.py"
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$prefix = Join-Path $project ("_tools\test-results\girotron-15b-usb-diag-" + $Controller + "-" + $stamp)

if (-not (Test-Path -LiteralPath $Image)) {
    throw "imagem nao encontrada: $Image"
}
if (-not (Test-Path -LiteralPath $Stick)) {
    throw "pen de teste nao encontrado: $Stick"
}

Write-Host "image   : $Image"
Write-Host "prefix  : $prefix"
Write-Host "usb     : $Controller (hid none)"

& python $runner --image $Image --prefix $prefix `
    --usb-controller $Controller --usb-hid none --usb-storage $Stick `
    --max-seconds $MaxSeconds --post-desktop-seconds $PostDesktopSeconds

$serial = "$prefix.serial.log"
Write-Host ""
Write-Host "=== marcadores de diagnostico USB ==="
Select-String -LiteralPath $serial -Pattern `
    'USB host startup|devmand log|linhas=|DEVMAND-TRACE|usb_disk|disco USB|usbd' `
    -ErrorAction SilentlyContinue | ForEach-Object { $_.Line }
Write-Host ""
Write-Host "serial: $serial"
