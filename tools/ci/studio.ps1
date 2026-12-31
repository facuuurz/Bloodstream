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
$exe = (Resolve-Path ./Bloodstream.exe).Path
$env:BLOOD_OBS_TRACE = "1"; $env:BLOOD_OBS_HOME = "$env:RUNNER_TEMP\studio"; New-Item -ItemType Directory -Force $env:BLOOD_OBS_HOME | Out-Null
$shots = Join-Path (Get-Location) "out"
# Start light: this machine renders in software.
'{"schema":1,"fps":30,"out_w":1280,"out_h":720,"video_kbps":6000}' | Set-Content "$env:BLOOD_OBS_HOME\settings.json" -NoNewline
function Shot($n) { $b = [System.Windows.Forms.SystemInformation]::VirtualScreen; $m = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($m); $g.CopyFromScreen(0, 0, 0, 0, $m.Size); $m.Save("$shots\$n.png"); $g.Dispose(); $m.Dispose() }
$pe = [IO.File]::ReadAllBytes($exe); $at = [BitConverter]::ToInt32($pe, 60) + 24 + 68
if ([BitConverter]::ToUInt16($pe, $at) -ne 2) { throw "the program would open a console window" }
$sw = [Diagnostics.Stopwatch]::StartNew()
$p = Start-Process $exe -PassThru -RedirectStandardOutput "$shots\studio.log" -RedirectStandardError "$shots\studio.err"
$h = [IntPtr]::Zero
while ($h -eq [IntPtr]::Zero -and $sw.Elapsed.TotalSeconds -lt 20) { Start-Sleep -Milliseconds 20; $h = [U]::FindWindowW([NullString]::Value, "Bloodstream") }
if ($h -eq [IntPtr]::Zero) { Get-Content "$shots\studio.*"; throw "the studio window never opened" }
"window after $([int]$sw.Elapsed.TotalMilliseconds) ms"
Start-Sleep 3; [U]::SetForegroundWindow($h) | Out-Null; [U]::MoveWindow($h, 200, 60, 1256, 779, $true) | Out-Null; Start-Sleep 2
$r = New-Object U+RECT; [U]::GetClientRect($h, [ref]$r) | Out-Null; $W = $r.R; $Ht = $r.B; "client $W x $Ht"
function Go($x, $y) { $q = New-Object U+POINT; $q.X = $x; $q.Y = $y; [U]::ClientToScreen($h, [ref]$q) | Out-Null; [U]::SetCursorPos($q.X, $q.Y) | Out-Null; Start-Sleep -Milliseconds 120 }
function Click($x, $y) { Go $x $y; [U]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 120; [U]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 2600 }
function Drag($x0, $y0, $x1, $y1) { Go $x0 $y0; [U]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); for ($i = 1; $i -le 12; $i++) { Go ([int]($x0 + ($x1 - $x0) * $i / 12)) ([int]($y0 + ($y1 - $y0) * $i / 12)) }; [U]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 700 }
Shot "ui-1-open"
$dock = $Ht - 26 - 236
Click ($W - 114) ($dock + 14 + 19)            # Start recording
Start-Sleep 3
Click 322 ($dock + 19); Shot "ui-2-add"      # Add source
[System.Windows.Forms.SendKeys]::SendWait("{ESC}"); Start-Sleep -Milliseconds 2600
Click 114 ($dock + 19); Start-Sleep 1         # Add scene
Shot "ui-3-scene"
[System.Windows.Forms.SendKeys]::SendWait("^1"); Start-Sleep 3
Drag 600 300 520 260; Shot "ui-4-drag"
[System.Windows.Forms.SendKeys]::SendWait("^z"); Start-Sleep 3
Click ($W - 27) 23; Shot "ui-5-settings"
[System.Windows.Forms.SendKeys]::SendWait("{ESC}"); Start-Sleep -Milliseconds 2600
Click ($W - 150) ($dock + 14 + 19); Start-Sleep 3; Shot "ui-6-saved"
# Settings > Video > Test my PC, then the report goes to the clipboard.
Click ($W - 27) 23; Click ($W / 2 - 141) ($Ht / 2 - 170); Shot "ui-6-video"
Click ($W / 2 - 266) ($Ht / 2 + 126); Start-Sleep 12; Shot "ui-6-report"
Click ($W / 2 - 292) ($Ht / 2 + 233); $report = [System.Windows.Forms.Clipboard]::GetText(); $report
if ($report -notmatch "PASSED  H264 Encoder MFT") { throw "Test my PC gave no report" }
[System.Windows.Forms.SendKeys]::SendWait("{ESC}"); Start-Sleep -Milliseconds 2600
# A picture through the Windows file dialog, then a text typed on the keyboard.
$pic = "$env:BLOOD_OBS_HOME\foto.png"; Copy-Item assets/logo.png $pic
Click 322 ($dock + 19); Click ($W / 2) ($Ht / 2 - 141 + 46 * 4); Start-Sleep 3; Shot "ui-7-dialog"
[System.Windows.Forms.SendKeys]::SendWait($pic); Start-Sleep 1; [System.Windows.Forms.SendKeys]::SendWait("{ENTER}"); Start-Sleep 4
[U]::SetForegroundWindow($h) | Out-Null
Click 322 ($dock + 19); Click ($W / 2) ($Ht / 2 - 141 + 46 * 6); Click ($W / 2) ($Ht / 2 - 6)
[System.Windows.Forms.SendKeys]::SendWait("Hola"); Start-Sleep 2; [System.Windows.Forms.SendKeys]::SendWait("{ENTER}"); Start-Sleep 3
Shot "ui-8-added"
$q = Get-Process -Id $p.Id; "memory while open: $([int]($q.WorkingSet64 / 1MB)) MB"
$p.CloseMainWindow() | Out-Null
if (-not $p.WaitForExit(20000)) { $p.Kill(); throw "the studio did not close" }
"exit code $($p.ExitCode)"
$proj = Get-Content "$env:BLOOD_OBS_HOME\project.json" -Raw | ConvertFrom-Json; "scenes $($proj.scenes.Count)"
if ($proj.scenes.Count -ne 2) { throw "the Add scene click was lost" }
$kinds = ($proj.scenes | ForEach-Object { $_.items } | ForEach-Object { $_.source.type }) -join " "; "sources $kinds"
if ($kinds -notmatch "image") { throw "the picture chosen in the file dialog was not added" }
if ($kinds -notmatch "text") { throw "the typed text was not added" }
Get-Content "$shots\studio.log", "$shots\studio.err"
$f = Get-ChildItem $env:BLOOD_OBS_HOME -Filter "Bloodstream*.mp4"
if (-not $f) { throw "no recording was saved" }
ffprobe -v error -count_frames -show_entries stream=codec_name,width,height,nb_read_frames,duration -of compact $f[0].FullName
$err = ffmpeg -v error -i $f[0].FullName -f null - 2>&1 | Out-String; if ($err.Trim()) { throw "decode errors: $err" }
Copy-Item $f[0].FullName out/studio.mp4
if (-not (Test-Path "$env:BLOOD_OBS_HOME\project.json")) { throw "the project was not saved" }
# With "hide this window" on, a screenshot must show what is behind it.
$set = Get-Content "$env:BLOOD_OBS_HOME\settings.json" -Raw | ConvertFrom-Json; $set.cloak = $true; $set | ConvertTo-Json -Depth 6 | Set-Content "$env:BLOOD_OBS_HOME\settings.json" -NoNewline
$p = Start-Process $exe -PassThru; Start-Sleep 8; Shot "ui-9-hidden"
$h = [U]::FindWindowW([NullString]::Value, "Bloodstream"); "hidden window exists: $($h -ne [IntPtr]::Zero)"
$p.CloseMainWindow() | Out-Null; if (-not $p.WaitForExit(20000)) { $p.Kill(); throw "the hidden studio did not close" }
# A first start: the assistant opens by itself, and its last page records a clip of ten seconds.
$env:BLOOD_OBS_HOME = "$env:RUNNER_TEMP\first"; New-Item -ItemType Directory -Force $env:BLOOD_OBS_HOME | Out-Null
$p = Start-Process $exe -PassThru; Start-Sleep 8; $h = [U]::FindWindowW([NullString]::Value, "Bloodstream")
[U]::SetForegroundWindow($h) | Out-Null; [U]::MoveWindow($h, 200, 60, 1256, 779, $true) | Out-Null; Start-Sleep 2; Shot "ui-10-welcome"
for ($i = 1; $i -le 4; $i++) { Click ($W / 2 + 197) ($Ht / 2 + 171); if ($i -eq 4) { Click ($W / 2) ($Ht / 2 - 137); Shot "ui-10-quality" } }
Click ($W / 2 + 197) ($Ht / 2 + 171); Click ($W / 2 - 170) ($Ht / 2 - 115); Start-Sleep 25; Shot "ui-11-clip"
Click ($W / 2 + 197) ($Ht / 2 + 171)
$p.CloseMainWindow() | Out-Null; if (-not $p.WaitForExit(20000)) { $p.Kill(); throw "the studio did not close after the first steps" }
$f = Get-ChildItem $env:BLOOD_OBS_HOME -Filter "Test clip*.mp4"; if (-not $f) { throw "the first steps recorded no clip" }
$len = [double](ffprobe -v error -show_entries format=duration -of csv=p=0 $f[0].FullName); "test clip $len s"
if ($len -lt 9 -or $len -gt 14) { throw "the test clip has the wrong length" }
if (-not (Get-Content "$env:BLOOD_OBS_HOME\settings.json" -Raw | ConvertFrom-Json).welcomed) { throw "the first steps would open again" }
"studio verified"
