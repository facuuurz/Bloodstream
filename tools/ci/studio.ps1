# Drives the real studio window with real mouse and keyboard input, records with it and checks the file.
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class U {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte k, byte s, uint f, UIntPtr e);
  [DllImport("user32.dll")] public static extern IntPtr FindWindowW([MarshalAs(UnmanagedType.LPWStr)] string c, [MarshalAs(UnmanagedType.LPWStr)] string t);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int t, bool r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int n);
  public struct POINT { public int X, Y; } public struct RECT { public int L, T, R, B; }
}
"@
[U]::SetProcessDPIAware() | Out-Null
$exe = (Resolve-Path ./blood-obs.exe).Path
$env:BLOOD_OBS_TRACE = "1"; $env:BLOOD_OBS_HOME = "$env:RUNNER_TEMP\studio"; New-Item -ItemType Directory -Force $env:BLOOD_OBS_HOME | Out-Null
$shots = Join-Path (Get-Location) "out"
# Start light: this machine renders in software.
'{"schema":1,"fps":30,"out_w":1280,"out_h":720,"video_kbps":6000}' | Set-Content "$env:BLOOD_OBS_HOME\settings.json" -NoNewline
function Shot($n) { $b = [System.Windows.Forms.SystemInformation]::VirtualScreen; $m = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($m); $g.CopyFromScreen(0, 0, 0, 0, $m.Size); $m.Save("$shots\$n.png"); $g.Dispose(); $m.Dispose() }
$sw = [Diagnostics.Stopwatch]::StartNew()
$p = Start-Process $exe -PassThru -RedirectStandardOutput "$shots\studio.log" -RedirectStandardError "$shots\studio.err"
$h = [IntPtr]::Zero
while ($h -eq [IntPtr]::Zero -and $sw.Elapsed.TotalSeconds -lt 20) { Start-Sleep -Milliseconds 20; $h = [U]::FindWindowW([NullString]::Value, "Blood OBS") }
if ($h -eq [IntPtr]::Zero) { Get-Content "$shots\studio.*"; throw "the studio window never opened" }
"window after $([int]$sw.Elapsed.TotalMilliseconds) ms"
Start-Sleep 3; [U]::SetForegroundWindow($h) | Out-Null; [U]::MoveWindow($h, 200, 60, 1456, 939, $true) | Out-Null; Start-Sleep 2
$r = New-Object U+RECT; [U]::GetClientRect($h, [ref]$r) | Out-Null; $W = $r.R; $Ht = $r.B; "client $W x $Ht"
function Go($x, $y) { $q = New-Object U+POINT; $q.X = $x; $q.Y = $y; [U]::ClientToScreen($h, [ref]$q) | Out-Null; [U]::SetCursorPos($q.X, $q.Y) | Out-Null; Start-Sleep -Milliseconds 120 }
function Click($x, $y) { Go $x $y; [U]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 120; [U]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 700 }
function Drag($x0, $y0, $x1, $y1) { Go $x0 $y0; [U]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); for ($i = 1; $i -le 12; $i++) { Go ([int]($x0 + ($x1 - $x0) * $i / 12)) ([int]($y0 + ($y1 - $y0) * $i / 12)) }; [U]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 700 }
Shot "ui-1-open"
$dock = $Ht - 26 - 236
Click ($W - 114) ($dock + 14 + 19)            # Start recording
Start-Sleep 3
Click 322 ($dock + 19); Shot "ui-2-add"      # Add source
[System.Windows.Forms.SendKeys]::SendWait("{ESC}"); Start-Sleep -Milliseconds 500
Click 114 ($dock + 19); Start-Sleep 1         # Add scene
Shot "ui-3-scene"
[System.Windows.Forms.SendKeys]::SendWait("^1"); Start-Sleep 1
Drag 600 300 520 260; Shot "ui-4-drag"
[System.Windows.Forms.SendKeys]::SendWait("^z"); Start-Sleep -Milliseconds 500
Click ($W - 27) 23; Shot "ui-5-settings"
[System.Windows.Forms.SendKeys]::SendWait("{ESC}"); Start-Sleep -Milliseconds 500
Click ($W - 150) ($dock + 14 + 19); Start-Sleep 3; Shot "ui-6-saved"
$q = Get-Process -Id $p.Id; "memory while open: $([int]($q.WorkingSet64 / 1MB)) MB"
$p.CloseMainWindow() | Out-Null
if (-not $p.WaitForExit(20000)) { $p.Kill(); throw "the studio did not close" }
"exit code $($p.ExitCode)"
$proj = Get-Content "$env:BLOOD_OBS_HOME\project.json" -Raw | ConvertFrom-Json; "scenes $($proj.scenes.Count)"
if ($proj.scenes.Count -ne 2) { throw "the Add scene click was lost" }
Get-Content "$shots\studio.log", "$shots\studio.err"
$f = Get-ChildItem $env:BLOOD_OBS_HOME -Filter "Blood OBS*.mp4"
if (-not $f) { throw "no recording was saved" }
ffprobe -v error -count_frames -show_entries stream=codec_name,width,height,nb_read_frames,duration -of compact $f[0].FullName
$err = ffmpeg -v error -i $f[0].FullName -f null - 2>&1 | Out-String; if ($err.Trim()) { throw "decode errors: $err" }
Copy-Item $f[0].FullName out/studio.mp4
if (-not (Test-Path "$env:BLOOD_OBS_HOME\project.json")) { throw "the project was not saved" }
"studio verified"
