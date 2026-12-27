param([string]$pat, [string[]]$files)
$out = @()
foreach ($f in $files) {
  $i = 0
  foreach ($l in [System.IO.File]::ReadLines($f)) {
    $i++
    if ($l -match $pat) { $out += ("{0}:{1}: {2}" -f (Split-Path $f -Leaf), $i, $l.Trim()) }
  }
}
$out | Select-Object -First 200 | ForEach-Object { Write-Output $_ }
