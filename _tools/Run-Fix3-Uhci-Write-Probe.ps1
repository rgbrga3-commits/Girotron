# Corrida UHCI contra um pendrive gravavel, com veredicto por SHA-256.
# Lancado destacado pelo Cline: escreve tudo em ficheiros para poder ser
# consultado mesmo que o terminal que o lanca se feche.
$ErrorActionPreference = 'Continue'
$root   = 'C:\Users\Windows\Downloads\projetos\girotron-minix'
Set-Location -LiteralPath $root
$img    = "$root\_tools\downloads\girotron-15b-usbd-fix3-20261122.img"
$stick  = "$root\_tools\test-results\girotron-usb-hdc-log-stick.img"
$prefix = '_tools\test-results\girotron-15b-fix3-uhci-write'
$out    = "$root\_tools\test-results\girotron-15b-fix3-uhci-write.run.txt"

function Say([string]$m) {
    $line = (Get-Date -Format 'HH:mm:ss') + ' ' + $m
    Add-Content -LiteralPath $out -Value $line -Encoding utf8
}

'=== inicio ' + (Get-Date) | Set-Content -LiteralPath $out -Encoding utf8
Say ('imagem ' + (Get-Item -LiteralPath $img).Length + ' bytes')
$before = (Get-FileHash -LiteralPath $stick -Algorithm SHA256).Hash
Say ('stick antes  ' + $before)

& python "$root\_tools\Run-GiroTron-QEMU-Image.py" --image $img --prefix $prefix `
    --usb-controller uhci --usb-hid none --ps2 `
    --usb-storage $stick --usb-storage-writable `
    --display sdl --shots --sendkeys-delay 1.5 `
    --wait-marker 'GiroTron Desktop: pronto' `
    --sendkeys 'sleep:150,esc,sleep:2,tab,sleep:1,tab,sleep:1,tab,sleep:1,tab,sleep:1,enter,sleep:8,enter,sleep:20,esc,sleep:10' `
    --max-seconds 540 --post-desktop-seconds 360 2>&1 |
    Out-File -LiteralPath "$prefix.runner.txt" -Encoding utf8
Say ('runner terminou com codigo ' + $LASTEXITCODE)

$after = (Get-FileHash -LiteralPath $stick -Algorithm SHA256).Hash
Say ('stick depois ' + $after)
if ($before -eq $after) { Say 'VEREDICTO: SEM GRAVACAO' }
else { Say 'VEREDICTO: *** GRAVACAO DETETADA ***' }
Say '=== fim ' + (Get-Date)
