# Runs the code of v0.1.1 and the new one against the same simulated drivers. Evidence only; nothing here fails the run.
$new = (Resolve-Path ./new.exe).Path; $old = (Resolve-Path ./old.exe).Path; $tmp = $env:RUNNER_TEMP
$mover = Start-Process pwsh -ArgumentList '-NoProfile','-File','tools/ci/mover.ps1' -PassThru; Start-Sleep 4
function Judge($f) {
  if (-not (Test-Path $f)) { "   no file"; return }
  $j = ffprobe -v error -count_frames -count_packets -show_streams -of json $f | ConvertFrom-Json; $v = $j.streams | Where-Object codec_type -eq video; $a = $j.streams | Where-Object codec_type -eq audio
  $e = @(ffmpeg -v error -i $f -f null - 2>&1).Count
  $l = @(ffmpeg -v error -i $f -map 0:v -vf "signalstats,metadata=print:key=lavfi.signalstats.YMAX:file=-" -f null - 2>$null | Select-String "YMAX=(\d+)" | ForEach-Object { [int]$_.Matches[0].Groups[1].Value })
  "   video $($v.width)x$($v.height) packets $($v.nb_read_packets) decoded $($v.nb_read_frames) black $(@($l | Where-Object { $_ -lt 40 }).Count) | audio packets $($a.nb_read_packets) | error lines $e"
  if ($f -notlike "*.flv") { "   Media Foundation: $(& $new check $f | Out-String)".Trim() }
}
foreach ($fault in "", "header,all", "nokey,all") { foreach ($x in @("old", $old), @("new", $new)) {
  "== record, $($x[0]) code, fault '$fault'"
  $o = "$tmp\$($x[0])-$($fault -replace ',','-').mp4"; $env:BLOOD_OBS_FAULT = $fault; & $x[1] record $o --seconds 4 | Out-Host; "   exit $LASTEXITCODE"; $env:BLOOD_OBS_FAULT = ""; Judge $o
} }
foreach ($fault in "header,all", "nokey,all") { foreach ($x in @("old", $old), @("new", $new)) {
  "== stream with the replay buffer on, $($x[0]) code, fault '$fault'"
  $o = "$tmp\s-$($x[0])-$($fault -replace ',','-')"; $s = Start-Process python -ArgumentList "tools/ci/rtmpsink.py","19350",$o -PassThru -WindowStyle Hidden; Start-Sleep 2
  $env:BLOOD_OBS_FAULT = $fault; & $x[1] stream rtmp://127.0.0.1:19350/live --key K1 --seconds 6 --replay 15 | Out-Host; "   exit $LASTEXITCODE"; $env:BLOOD_OBS_FAULT = ""; Start-Sleep 1; Stop-Process $s; Judge "$o-1.flv"
} }
Stop-Process $mover
