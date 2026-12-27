param([int]$Rondas = 30, [int]$Pausa = 40, [string]$Prefixo)
$script = "C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tmp-focus-shot.ps1"
for ($i = 1; $i -le $Rondas; $i++) {
  $alvo = "{0}-{1:d2}.png" -f $Prefixo, $i
  $proc = Start-Process -FilePath powershell -ArgumentList @("-NoProfile","-ExecutionPolicy","Bypass","-File",$script,"-Out",$alvo) -PassThru -WindowStyle Hidden
  try { $proc | Wait-Process -Timeout 60 -ErrorAction Stop } catch { }
  if (-not $proc.HasExited) { $proc | Stop-Process -Force -ErrorAction SilentlyContinue }
  Start-Sleep -Seconds $Pausa
}
Write-Output "fim"
