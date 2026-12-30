# Streams to a local server over RTMP and RTMPS. Nothing leaves this machine.
$ErrorActionPreference = "Stop"
$exe = (Resolve-Path ./Bloodstream.exe).Path; $tmp = $env:RUNNER_TEMP; $bad = @()
$ssl = "C:\Program Files\Git\usr\bin\openssl.exe"
$prev = $ErrorActionPreference; $ErrorActionPreference = "Continue"
& $ssl req -x509 -newkey rsa:2048 -nodes -days 2 -keyout "$tmp\k.pem" -out "$tmp\c.pem" -subj "/CN=localhost" -addext "subjectAltName=DNS:localhost" 2>&1 | Out-Null
$ErrorActionPreference = $prev
$px = Start-Process python -ArgumentList "tools/rtmpsproxy/proxy.py","$tmp\c.pem","$tmp\k.pem","19443","19350" -PassThru -WindowStyle Hidden
Start-Sleep 2
function Live($name, $url) {
  $s = Start-Process ffmpeg -ArgumentList "-v","error","-y","-listen","1","-i","rtmp://127.0.0.1:19350/live/K1","-c","copy","$tmp\$name.flv" -PassThru -WindowStyle Hidden
  Start-Sleep 2
  & $exe stream $url --key K1 --seconds 5 | Tee-Object "out/$name.log"; $code = $LASTEXITCODE
  $s.WaitForExit(8000) | Out-Null; if (-not $s.HasExited) { $s.Kill() }
  if ($code -ne 0) { $script:bad += "$name exit $code"; return }
  $n = ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 "$tmp\$name.flv"
  "$name frames received: $n"
  if ([int]($n -split ',')[0] -lt 100) { $script:bad += "$name received only $n frames" }
}
Live "rtmp" "rtmp://127.0.0.1:19350/live"
"--- certificate nobody trusts"
$out = & $exe stream rtmps://localhost:19443/live --key K1 --seconds 15 | Out-String; $out
if ($LASTEXITCODE -eq 0 -or $out -notmatch "not trusted") { $bad += "an untrusted certificate was not refused" }
Import-Certificate -FilePath "$tmp\c.pem" -CertStoreLocation Cert:\LocalMachine\Root | Out-Null
Live "rtmps" "rtmps://localhost:19443/live"
Stop-Process $px -ErrorAction SilentlyContinue
if ($bad) { "FAILED:"; $bad; exit 1 }
"streaming verified"
