# Corre um script .sh no WSL (distro GiroTronUbuntu2204) sem prender o terminal.
# Uso:  & C:\...\_tools\tmp-w.ps1 <script.sh> <log.txt>
param(
    [Parameter(Mandatory = $true)][string]$Sh,
    [string]$Log = ''
)
$base = 'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools'
if (-not $Log) { $Log = [System.IO.Path]::ChangeExtension($Sh, '.out.txt') }
$shWsl = '/mnt/c/' + ($Sh -replace '^C:\\', '' -replace '\\', '/')
$logWsl = '/mnt/c/' + ($Log -replace '^C:\\', '' -replace '\\', '/')
if (Test-Path -LiteralPath $Log) { Remove-Item -LiteralPath $Log -Force }
$argList = @('-d', 'GiroTronUbuntu2204', '-e', 'sh', '-c', "sh '$shWsl' > '$logWsl' 2>&1; echo FIM-DO-SCRIPT >> '$logWsl'")
$p = Start-Process -FilePath 'wsl.exe' -ArgumentList $argList -WindowStyle Hidden -PassThru
$n = 0
while ($n -lt 120) {
    if ((Test-Path -LiteralPath $Log) -and ((Get-Item -LiteralPath $Log).Length -gt 0)) {
        $txt = Get-Content -LiteralPath $Log -Raw -ErrorAction SilentlyContinue
        if ($txt -match 'FIM-DO-SCRIPT') { break }
    }
    Start-Sleep -Milliseconds 500
    $n++
}
Write-Output ('wsl-run n=' + $n + ' log=' + $Log)
