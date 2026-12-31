# End-to-end recordings of the real Windows desktop, checked with ffprobe and by decoding every frame.
$ErrorActionPreference = "Stop"
$exe = (Resolve-Path ./Bloodstream.exe).Path
$failed = @()
& $exe devices | Tee-Object out/devices.txt
# Something that moves, so captured frames differ.
$mover = Start-Process pwsh -ArgumentList '-NoProfile','-File',"$PSScriptRoot/mover.ps1" -PassThru
Start-Sleep 4

function Test-Recording($name, $argsList, $w, $h, $fps, $seconds, $codecAudio = "aac", $slack = 1.0) {
  "=== $name"
  $out = "out/$name"
  & $exe record $out @argsList 2>&1 | Tee-Object "out/$name.log"
  if ($LASTEXITCODE -ne 0) { $script:failed += "$name exit $LASTEXITCODE"; return }
  $j = ffprobe -v error -count_frames -count_packets -show_streams -show_format -of json $out | ConvertFrom-Json
  $v = $j.streams | Where-Object codec_type -eq video; $a = $j.streams | Where-Object codec_type -eq audio
  $dur = [double]$j.format.duration
  $uniq = (ffmpeg -v error -i $out -map 0:v -vf mpdecimate -f framemd5 - | Where-Object { $_ -notmatch '^#' }).Count
  $err = ffmpeg -v error -i $out -f null - 2>&1 | Out-String
  # Every frame has to show something: the brightest point of a black picture is 16.
  $luma = @(ffmpeg -v error -i $out -map 0:v -vf "signalstats,metadata=print:key=lavfi.signalstats.YMAX:file=-" -f null - | Select-String "YMAX=(\d+)" | ForEach-Object { [int]$_.Matches[0].Groups[1].Value })
  $dark = @($luma | Where-Object { $_ -lt 40 }).Count
  "video $($v.codec_name) $($v.profile) $($v.width)x$($v.height) $($v.avg_frame_rate) frames $($v.nb_read_frames) distinct $uniq | audio $($a.codec_name) $($a.sample_rate) frames $($a.nb_read_frames) | $dur s | black $dark of $($luma.Count)"
  if ($v.codec_name -ne "h264" -or $v.width -ne $w -or $v.height -ne $h) { $script:failed += "$name wrong video format" }
  if (-not $a) { $script:failed += "$name has no audio track" }
  if ([math]::Abs($dur - $seconds) -gt $slack) { $script:failed += "$name lasts $dur s, expected $seconds" }
  if ($uniq -lt 5) { $script:failed += "$name has only $uniq distinct frames" }
  if ($err.Trim()) { $script:failed += "$name decode errors: $err" }
  if (-not $luma.Count -or $dark) { $script:failed += "$name has $dark black frames of $($luma.Count)" }
  if ([int]$v.nb_read_frames -ne [int]$v.nb_read_packets) { $script:failed += "$name decodes $($v.nb_read_frames) of $($v.nb_read_packets) frames" }
  # The same file through Media Foundation, as the players of Windows read it.
  $win = & $exe check $out 2>&1 | Out-String; $code = $LASTEXITCODE; "  $($win.Trim())"
  if ($code -eq 2 -and $name -like "*.mkv") { "  this Windows has no reader for MKV" }
  elseif ($code) { $script:failed += "$name does not play in Windows: $win" }
  elseif ($win -notmatch "pictures (\d+)" -or [int]$Matches[1] -lt [int]$v.nb_read_frames - 1) { $script:failed += "$name shows too few pictures in Windows: $win" }
  elseif ($win -match "sound 0\b" -or $win -notmatch "black 0\b") { $script:failed += "$name is silent or black in Windows: $win" }
}
$env:BLOOD_OBS_TRACE = "1"; $env:BLOOD_OBS_CAPTURE = "wgc"
Test-Recording "wgc-720p30.mp4" @("--seconds","5","--size","1280x720","--fps","30") 1280 720 30 5
$env:BLOOD_OBS_CAPTURE = "dxgi"
Test-Recording "dxgi-720p30.mkv" @("--seconds","5","--size","1280x720","--fps","30","--container","mkv") 1280 720 30 5
$env:BLOOD_OBS_CAPTURE = ""
Test-Recording "pause.mp4" @("--seconds","8","--pause","2,5","--fps","30") 1280 720 30 5
Test-Recording "crashsafe.mp4" @("--seconds","4","--container","fmp4","--replay","15") 1280 720 30 4
Test-Recording "1080p60.mp4" @("--seconds","4","--size","1920x1080","--fps","60","--kbps","12000") 1920 1080 60 4
"=== doctor"
& $exe doctor out/doctor.txt | Out-Host
if ($LASTEXITCODE) { $failed += "doctor finds no encoder that works" }
if (Select-String -Path out/doctor.txt -Pattern "FAILED|THEY DIFFER") { $failed += "doctor finds a fault in Microsoft's encoder" }
"=== dump"
$env:BLOOD_OBS_DUMP = "$PWD/out/dump"; & $exe record out/dumped.mp4 --seconds 2 | Out-Host; $env:BLOOD_OBS_DUMP = ""
$raw = Get-ChildItem out/dump/*.h264 | Sort-Object Name | Select-Object -Last 1
ffprobe -v error -count_frames -show_entries stream=codec_name,profile,width,height,nb_read_frames -of compact $raw.FullName
Get-Content ($raw.FullName -replace "h264$", "txt") -TotalCount 5
if (-not (Get-ChildItem out/dump/*.header0.bin)) { "this encoder gives no header" }
Remove-Item out/dump/*.h264

# Encoders that misbehave as a bad driver would. With "all" there is no good one to fall back on.
function Test-Fault($fault, $name, $say, $argsList = @()) {
  $env:BLOOD_OBS_FAULT = $fault
  Test-Recording $name (@("--seconds","4") + $argsList) 1280 720 30 4
  $env:BLOOD_OBS_FAULT = ""
  if ((Get-Content "out/$name.log" -Raw) -notmatch $say) { $script:failed += "$name does not say: $say" }
}
Test-Fault "header" "fault-header.mp4" "encoder\tFaulty encoder"
Test-Fault "header" "fault-header.mkv" "encoder\tFaulty encoder" @("--container","mkv")
Test-Fault "header" "fault-header-frag.mp4" "encoder\tFaulty encoder" @("--container","fmp4")
Test-Fault "nokey" "fault-nokey.mp4" "encoder\tFaulty encoder"
# A file that joins a running encoder which ignores requests has to wait for its next key frame, two seconds at most.
"=== fault-nokey while the encoder is at work"
$env:BLOOD_OBS_FAULT = "nokey"; Test-Recording "fault-nokey-running.mp4" @("--seconds","5","--replay","15") 1280 720 30 4 "aac" 1.2; $env:BLOOD_OBS_FAULT = ""
Test-Fault "bare" "fault-bare.mp4" "encoder\tFaulty encoder"
Test-Fault "black" "fault-black.mp4" "warning\tUsing .*come out black"
Test-Fault "silent" "fault-silent.mp4" "warning\tUsing .*delivered no video"
foreach ($f in "black", "silent") {
  "=== $f in every encoder"
  $env:BLOOD_OBS_FAULT = "$f,all"; $said = & $exe record "out/none-$f.mp4" --seconds 3 2>&1 | Out-String; $code = $LASTEXITCODE; $env:BLOOD_OBS_FAULT = ""; $said.Trim()
  if (-not $code -or $said -notmatch "No encoder on this PC" -or (Test-Path "out/none-$f.mp4")) { $failed += "$f in every encoder: exit $code, $said" }
}
"=== an encoder that stops in the middle"
$env:BLOOD_OBS_FAULT = "silent,late"; $said = & $exe record out/late.mp4 --seconds 20 2>&1 | Out-String; $code = $LASTEXITCODE; $env:BLOOD_OBS_FAULT = ""; $said.Trim()
if (-not $code -or $said -notmatch "no video for 3 seconds") { $failed += "a silent encoder goes unnoticed: exit $code, $said" }
"=== killed.mp4"
$p = Start-Process $exe -ArgumentList 'record','out/killed.mp4','--seconds','60' -PassThru
Start-Sleep 12; Stop-Process $p -Force; Start-Sleep 1
$left = [int](ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of default=nk=1:nw=1 out/killed.mp4)
"a recording killed after 12 s keeps $left frames"
if ($left -lt 90) { $failed += "killed.mp4 keeps $left frames" }
Stop-Process $mover -ErrorAction SilentlyContinue
ffmpeg -v error -y -ss 2 -i out/wgc-720p30.mp4 -frames:v 1 out/frame-wgc.png
ffmpeg -v error -y -ss 2 -i out/dxgi-720p30.mkv -frames:v 1 out/frame-dxgi.png
Get-ChildItem out -Include *.mp4,*.mkv -Recurse | Remove-Item
if ($failed) { "FAILED:"; $failed; exit 1 }
"all recordings verified"
