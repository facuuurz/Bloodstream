# Streams to a local server over RTMP and RTMPS. Nothing leaves this machine.
$ErrorActionPreference = "Stop"
$exe = (Resolve-Path ./Bloodstream.exe).Path; $tmp = $env:RUNNER_TEMP; $bad = @()
$ssl = "C:\Program Files\Git\usr\bin\openssl.exe"
$prev = $ErrorActionPreference; $ErrorActionPreference = "Continue"
& $ssl req -x509 -newkey rsa:2048 -nodes -days 2 -keyout "$tmp\k.pem" -out "$tmp\c.pem" -subj "/CN=localhost" -addext "subjectAltName=DNS:localhost" 2>&1 | Out-Null
$ErrorActionPreference = $prev
$px = Start-Process python -ArgumentList "tools/rtmpsproxy/proxy.py","$tmp\c.pem","$tmp\k.pem","19443","19350" -PassThru -WindowStyle Hidden
Start-Sleep 2
# What a viewer gets: pictures that decode without an error and are not black, and sound.
function Watch-Stream($name, $file, $least) {
  if (-not (Test-Path $file)) { $script:bad += "$name received nothing"; return }
  $j = ffprobe -v error -count_frames -count_packets -show_streams -of json $file | ConvertFrom-Json
  $v = $j.streams | Where-Object codec_type -eq video; $a = $j.streams | Where-Object codec_type -eq audio
  $err = ffmpeg -v error -i $file -f null - 2>&1 | Out-String
  $luma = @(ffmpeg -v error -i $file -map 0:v -vf "signalstats,metadata=print:key=lavfi.signalstats.YMAX:file=-" -f null - | Select-String "YMAX=(\d+)" | ForEach-Object { [int]$_.Matches[0].Groups[1].Value })
  $dark = @($luma | Where-Object { $_ -lt 40 }).Count
  "$name received: video $($v.width)x$($v.height) $($v.nb_read_frames) of $($v.nb_read_packets) frames, black $dark | audio $($a.codec_name) $($a.nb_read_packets) packets"
  if ([int]$v.nb_read_frames -lt $least -or $dark -or $v.width -ne 1280) { $script:bad += "$name has $($v.nb_read_frames) frames, $dark black" }
  if ([int]$a.nb_read_packets -lt $least) { $script:bad += "$name has $($a.nb_read_packets) audio packets" }
  if ($err.Trim()) { $script:bad += "$name decode errors: $err" }
}
$script:runs = 0
# Streams to a server that keeps every connection in a file of its own, and returns what the program said.
function Live($name, $url, $sink = @(), $more = @("--seconds","5"), $fault = "") {
  "=== $name"
  $s = Start-Process python -ArgumentList (@("tools/ci/rtmpsink.py","19350","$tmp\$name") + $sink) -PassThru -WindowStyle Hidden
  Start-Sleep 2; $env:BLOOD_OBS_FAULT = $fault
  & $exe stream $url --key K1SECRET @more 2>&1 | Tee-Object "out/$name.log"; $script:code = $LASTEXITCODE
  $env:BLOOD_OBS_FAULT = ""; Start-Sleep 1; Stop-Process $s -ErrorAction SilentlyContinue
  $script:said = Get-Content "out/$name.log" -Raw
  if ($script:said -match "K1SECRET") { $script:bad += "$name prints the stream key" }
}
function Ok($name) { if ($script:code) { $script:bad += "$name exit $script:code" } }
$plain = "rtmp://127.0.0.1:19350/live"
Live "rtmp" $plain; Ok "rtmp"; Watch-Stream "rtmp" "$tmp\rtmp-1.flv" 100
# The replay buffer keeps the encoder at work before the stream starts.
Live "rtmp-running" $plain @() @("--seconds","5","--replay","15"); Ok "rtmp-running"; Watch-Stream "rtmp-running" "$tmp\rtmp-running-1.flv" 80
Live "rtmp-again" $plain @("--drop","3") @("--seconds","14"); Ok "rtmp-again"
Watch-Stream "rtmp-again 1" "$tmp\rtmp-again-1.flv" 50; Watch-Stream "rtmp-again 2" "$tmp\rtmp-again-2.flv" 80
Live "fault-header" $plain @() @("--seconds","5") "header"; Ok "fault-header"; Watch-Stream "fault-header" "$tmp\fault-header-1.flv" 100
Live "fault-nokey" $plain @() @("--seconds","5","--replay","15") "nokey"; Ok "fault-nokey"; Watch-Stream "fault-nokey" "$tmp\fault-nokey-1.flv" 80
Live "fault-black" $plain @() @("--seconds","5") "black"; Ok "fault-black"; Watch-Stream "fault-black" "$tmp\fault-black-1.flv" 100
Live "fault-silent" $plain @() @("--seconds","5") "silent"; Ok "fault-silent"; Watch-Stream "fault-silent" "$tmp\fault-silent-1.flv" 100
Live "refused" $plain @("--reject"); if (-not $code -or $said -notmatch "BadName: stream \*\*\* is not allowed") { $bad += "a refusal is not explained" }
Live "hangup" $plain @("--hangup"); if (-not $code -or $said -notmatch "Is the stream key right") { $bad += "a server that hangs up is not explained" }
"--- certificate nobody trusts"
$out = & $exe stream rtmps://localhost:19443/live --key K1 --seconds 15 | Out-String; $out
if ($LASTEXITCODE -eq 0 -or $out -notmatch "not trusted") { $bad += "an untrusted certificate was not refused" }
Import-Certificate -FilePath "$tmp\c.pem" -CertStoreLocation Cert:\LocalMachine\Root | Out-Null
$safe = "rtmps://localhost:19443/live"
Live "rtmps" $safe; Ok "rtmps"; Watch-Stream "rtmps" "$tmp\rtmps-1.flv" 100
Live "rtmps-running" $safe @() @("--seconds","5","--replay","15"); Ok "rtmps-running"; Watch-Stream "rtmps-running" "$tmp\rtmps-running-1.flv" 80
Live "rtmps-again" $safe @("--drop","3") @("--seconds","14"); Ok "rtmps-again"
Watch-Stream "rtmps-again 1" "$tmp\rtmps-again-1.flv" 50; Watch-Stream "rtmps-again 2" "$tmp\rtmps-again-2.flv" 80
Stop-Process $px -ErrorAction SilentlyContinue
if ($bad) { "FAILED:"; $bad; exit 1 }
"streaming verified"
