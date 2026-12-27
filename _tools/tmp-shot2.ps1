param([string]$Out)
Add-Type -AssemblyName System.Drawing
$bmp = New-Object Drawing.Bitmap 1366, 768
$g = [Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
$bmp.Save($Out, [Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Output ("guardado " + $Out)
