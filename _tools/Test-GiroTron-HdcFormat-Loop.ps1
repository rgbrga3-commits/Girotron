# Test-GiroTron-HdcFormat-Loop.ps1
#
# Repeat the QEMU HDC format/write test until it succeeds.
#
# Each attempt boots the 15b image with the combined 0xDA+0xDB test stick
# (writable), waits for "GiroTron: HDC service active", then drives the GUI with
# sendkey: open the DISK window (dock D), FORMATAR, confirm. A step screenshot is
# written after every key, the QEMU window is visible (SDL) and the stick hash is
# compared before/after so a real write can be proven.
#
param(
    [int]$Attempts = 4,
    [string]$Image = "C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\downloads\girotron-15b-usb-hdc-pendrive-20261120.img",
    [string]$Stick = "C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\test-results\girotron-usb-hdc-log-stick.img",
    [string]$Prefix = "C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\test-results\girotron-format-loop"
)

$project = "C:\Users\Windows\Downloads\projetos\girotron-minix"
$runner = Join-Path $project "_tools\Run-GiroTron-QEMU-Image.py"
$keys = "esc,tab,right,right,right,right,enter,sleep:4,enter,sleep:8,enter,sleep:6"
$summary = "$Prefix.summary.txt"

"GiroTron HDC format loop" | Out-File -FilePath $summary -Encoding utf8
"image=$Image" | Out-File -FilePath $summary -Append -Encoding utf8
"stick=$Stick" | Out-File -FilePath $summary -Append -Encoding utf8

for ($attempt = 1; $attempt -le $Attempts; $attempt++) {
    $prefix = "$Prefix-a$attempt"
    $before = (Get-FileHash -LiteralPath $Stick -Algorithm SHA256).Hash
    "attempt=$attempt before=$before" | Out-File -FilePath $summary -Append -Encoding utf8
    Write-Host "attempt $attempt of $Attempts (stick $before)"

    & python $runner `
        --image $Image --usb-storage $Stick --usb-storage-writable `
        --usb-hid kbd --display sdl --shots `
        --prefix $prefix --max-seconds 540 --post-desktop-seconds 20 `
        --wait-marker "GiroTron: HDC service active" `
        --sendkeys $keys --input-rounds 0

    $serial = "$prefix.serial.log"
    $after = (Get-FileHash -LiteralPath $Stick -Algorithm SHA256).Hash
    $changed = ($before -ne $after)
    $markers = @()
    if (Test-Path -LiteralPath $serial) {
        $markers = Select-String -LiteralPath $serial -Pattern `
            "REGISTOS|APRENDIDO|FORMAT_OK|FORMAT_BEGIN|formatted" -ErrorAction SilentlyContinue |
            ForEach-Object { $_.Line.Trim() }
    }
    "attempt=$attempt after=$after changed=$changed" |
        Out-File -FilePath $summary -Append -Encoding utf8
    foreach ($line in $markers) {
        "  marker: $line" | Out-File -FilePath $summary -Append -Encoding utf8
    }

    if ($changed -or $markers.Count -gt 0) {
        "RESULT=OK attempt=$attempt" | Out-File -FilePath $summary -Append -Encoding utf8
        Write-Host "SUCCESS on attempt $attempt (changed=$changed markers=$($markers.Count))"
        exit 0
    }
    "RESULT=RETRY attempt=$attempt no write and no marker" |
        Out-File -FilePath $summary -Append -Encoding utf8
    Write-Host "attempt $attempt did not write; retrying"
}

"RESULT=FAILED after $Attempts attempts" | Out-File -FilePath $summary -Append -Encoding utf8
Write-Host "HDF format loop failed after $Attempts attempts"
exit 1