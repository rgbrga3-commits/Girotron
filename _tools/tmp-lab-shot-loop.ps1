param(
    [string]$Pasta = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\test-results',
    [int]$Pausa = 420,
    [int]$Rondas = 3,
    [int]$Porta = 4455
)

$py = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tmp-qmp-shot.py'
for ($i = 1; $i -le $Rondas; $i++) {
    Start-Sleep -Seconds $Pausa
    $alvo = Join-Path $Pasta ("lab-shot-{0:d2}.ppm" -f $i)
    # o QEMU pode ja ter saido; nesse caso nao ha o que capturar
    if (-not (Get-Process qemu-system-i386 -ErrorAction SilentlyContinue)) {
        "ronda $i : sem qemu" | Out-File -Append -Encoding utf8 (Join-Path $Pasta 'lab-shot.log')
        break
    }
    $saida = (python $py $alvo $Porta 2>&1 | Out-String)
    "ronda $i : $saida" | Out-File -Append -Encoding utf8 (Join-Path $Pasta 'lab-shot.log')
}
