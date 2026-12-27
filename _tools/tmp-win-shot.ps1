param([string]$Out)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Cap {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
}
"@
$q = Get-Process qemu-system-i386 -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $q) { Write-Output "sem qemu"; exit 1 }
$r = New-Object Cap+RECT
[void][Cap]::GetClientRect($q.MainWindowHandle, [ref]$r)
$w = $r.R - $r.L; $h2 = $r.B - $r.T
if ($w -le 0 -or $h2 -le 0) { Write-Output "janela sem area"; exit 1 }
$bmp = New-Object Drawing.Bitmap $w, $h2
$g = [Drawing.Graphics]::FromImage($bmp)
$dc = $g.GetHdc()
[void][Cap]::PrintWindow($q.MainWindowHandle, $dc, 0)
$g.ReleaseHdc($dc)
$bmp.Save($Out, [Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Write-Output ("guardado " + $Out + " " + $w + "x" + $h2)
