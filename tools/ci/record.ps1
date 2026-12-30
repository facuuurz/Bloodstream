# End-to-end recordings of the real Windows desktop, checked with ffprobe and by decoding every frame.
$ErrorActionPreference = "Stop"
$exe = (Resolve-Path ./Bloodstream.exe).Path
$failed = @()
& $exe devices | Tee-Object out/devices.txt
# Something that moves, so captured frames differ.
$mover = Start-Process pwsh -ArgumentList '-NoProfile','-File',"$PSScriptRoot/mover.ps1" -PassThru
Start-Sleep 4

function Test-Recording($name, $argsList, $w, $h, $fps, $seconds, $codecAudio = "aac") {
  "=== $name"
  $out = "out/$name"
  & $exe record $out @argsList 2>&1 | Tee-Object "out/$name.log"
  if ($LASTEXITCODE -ne 0) { $script:failed += "$name exit $LASTEXITCODE"; return }
  $j = ffprobe -v error -count_frames -show_streams -show_format -of json $out | ConvertFrom-Json
  $v = $j.streams | Where-Object codec_type -eq video; $a = $j.streams | Where-Object codec_type -eq audio
  $dur = [double]$j.format.duration
  $uniq = (ffmpeg -v error -i $out -map 0:v -vf mpdecimate -f framemd5 - | Where-Object { $_ -notmatch '^#' }).Count
  $err = ffmpeg -v error -i $out -f null - 2>&1 | Out-String
  "video $($v.codec_name) $($v.profile) $($v.width)x$($v.height) $($v.avg_frame_rate) frames $($v.nb_read_frames) distinct $uniq | audio $($a.codec_name) $($a.sample_rate) frames $($a.nb_read_frames) | $dur s"
  if ($v.codec_name -ne "h264" -or $v.width -ne $w -or $v.height -ne $h) { $script:failed += "$name wrong video format" }
  if (-not $a) { $script:failed += "$name has no audio track" }
  if ([math]::Abs($dur - $seconds) -gt 1.0) { $script:failed += "$name lasts $dur s, expected $seconds" }
  if ($uniq -lt 5) { $script:failed += "$name has only $uniq distinct frames" }
  if ($err.Trim()) { $script:failed += "$name decode errors: $err" }
}
$env:BLOOD_OBS_TRACE = "1"; $env:BLOOD_OBS_CAPTURE = "wgc"
Test-Recording "wgc-720p30.mp4" @("--seconds","5","--size","1280x720","--fps","30") 1280 720 30 5
$env:BLOOD_OBS_CAPTURE = "dxgi"
Test-Recording "dxgi-720p30.mkv" @("--seconds","5","--size","1280x720","--fps","30","--container","mkv") 1280 720 30 5
$env:BLOOD_OBS_CAPTURE = ""
$env:BLOOD_OBS_PROBE = "1" # the trial that hardware encoders go through
Test-Recording "pause.mp4" @("--seconds","8","--pause","2,5","--fps","30") 1280 720 30 5
Test-Recording "crashsafe.mp4" @("--seconds","4","--container","fmp4","--replay","15") 1280 720 30 4
Test-Recording "1080p60.mp4" @("--seconds","4","--size","1920x1080","--fps","60","--kbps","12000") 1920 1080 60 4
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
