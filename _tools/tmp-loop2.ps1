param([int]$Rondas = 20, [int]$Pausa = 45, [string]$Prefixo)
for ($i = 1; $i -le $Rondas; $i++) {
  $alvo = "{0}-{1:d2}.png" -f $Prefixo, $i
  & powershell -NoProfile -ExecutionPolicy Bypass -File "C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tmp-focus-shot.ps1" -Out $alvo | Out-Null
  Start-Sleep -Seconds $Pausa
}
