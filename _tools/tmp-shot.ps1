param([string]$Out, [string]$Keys = "", [int]$Wait = 0)
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win {
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int t, bool r);
}
"@
$p = Get-Process qemu-system-i386 -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $p) { Write-Output "sem janela QEMU"; exit 1 }
[Win]::MoveWindow($p.MainWindowHandle, 20, 20, 720, 540, $true) | Out-Null
[Win]::ShowWindow($p.MainWindowHandle, 9) | Out-Null
[Win]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
Start-Sleep -Milliseconds 800
if ($Keys -ne "") {
  $wsh = New-Object -ComObject WScript.Shell
  $wsh.AppActivate($p.Id) | Out-Null
  Start-Sleep -Milliseconds 500
  $wsh.SendKeys($Keys)
  Start-Sleep -Seconds 2
}
if ($Wait -gt 0) { Start-Sleep -Seconds $Wait }
$b = [Windows.Forms.Screen]::PrimaryScreen.Bounds
$bmp = New-Object Drawing.Bitmap $b.Width, $b.Height
$g = [Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen(0, 0, 0, 0, $bmp.Size)
$bmp.Save($Out, [Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Output ("guardado " + $Out)
