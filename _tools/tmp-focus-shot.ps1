param([string]$Out, [string]$Tecla = "")
Add-Type -AssemblyName System.Drawing,System.Windows.Forms
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Foc {
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
}
"@
$q = Get-Process qemu-system-i386 -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $q) { Write-Output "sem qemu"; exit 1 }
[void][Foc]::ShowWindow($q.MainWindowHandle, 9)
[void][Foc]::BringWindowToTop($q.MainWindowHandle)
[void][Foc]::SetForegroundWindow($q.MainWindowHandle)
Start-Sleep -Milliseconds 1200
if ($Tecla -ne "") {
  [Windows.Forms.SendKeys]::SendWait($Tecla)
  Start-Sleep -Milliseconds 1500
}
$bmp = New-Object Drawing.Bitmap 1366, 768
$g = [Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
$bmp.Save($Out, [Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Output ("guardado " + $Out)
