# Packs an executable into out/Bloodstream-<version>-windows-x64.zip and records with the unpacked copy.
param([string]$Exe, [string]$Version)
$ErrorActionPreference = "Stop"
python tools/ci/harden.py $Exe; if ($LASTEXITCODE) { throw "the program would load DLLs from its own folder" }
python tools/ci/promises.py $Exe; if ($LASTEXITCODE) { throw "the program does something SECURITY.md rules out" }
$n = "Bloodstream-$Version-windows-x64"; New-Item -ItemType Directory -Force "pkg/$n", out | Out-Null
Copy-Item $Exe "pkg/$n/Bloodstream.exe"; Copy-Item tools/release/README.txt, tools/release/Diagnose.cmd, CHANGELOG.md, THIRD_PARTY_NOTICES.md "pkg/$n"
Copy-Item LICENSE "pkg/$n/LICENSE.txt"; Copy-Item licenses "pkg/$n/licenses" -Recurse
Compress-Archive "pkg/$n" "out/$n.zip" -CompressionLevel Optimal -Force
"$((Get-FileHash "out/$n.zip").Hash.ToLower())  $n.zip" | Set-Content out/SHA256SUMS.txt
"exe bytes $((Get-Item $Exe).Length)  zip bytes $((Get-Item "out/$n.zip").Length)"
$needs = & "$env:VCToolsInstallDir/bin/Hostx64/x64/dumpbin.exe" /nologo /dependents $Exe | Select-String "^\s+(\S+\.dll)\s*$" | ForEach-Object { $_.Matches[0].Groups[1].Value }
"needs: $($needs -join ' ')"
if ($needs -match "vcruntime|msvcp") { throw "a clean Windows does not have $($needs -match 'vcruntime|msvcp')" }
python tools/ci/isa.py $Exe; if ($LASTEXITCODE) { throw "the program needs a newer processor than it says" }
Expand-Archive "out/$n.zip" check -Force; $run = "check/$n/Bloodstream.exe"
& $run record check/smoke.mp4 --seconds 4 | Out-Host # a windowed program: only a pipe makes PowerShell wait
if ($LASTEXITCODE) { throw "the packaged program could not record" }
ffprobe -v error -count_frames -show_entries stream=codec_name,width,height,nb_read_frames,duration -of compact check/smoke.mp4
$e = ffmpeg -v error -i check/smoke.mp4 -f null - 2>&1 | Out-String; if ($e.Trim()) { throw $e }
& $run check check/smoke.mp4 | Out-Host; if ($LASTEXITCODE) { throw "the recording does not play in Windows" }
cmd /c "check\$n\Diagnose.cmd nopause" | Out-Host
$d = Get-Content "check/$n/bloodstream-diagnosis.txt" -Raw; if ($d -notmatch "starts: yes") { throw "the diagnosis is wrong: $d" }
# DLLs that somebody left next to the program must not be loaded. These are no programs at all, so loading one would fail.
$plant = "winmm", "dwmapi", "d3d11", "d3d12", "dxgi", "dwrite", "dcomp", "secur32", "mfplat", "mfreadwrite", "d3dcompiler_47", "bcrypt", "version", "wtsapi32"
foreach ($d in $plant) { "planted" | Set-Content "check/$n/$d.dll" }
& $run help | Out-Host; if ($LASTEXITCODE) { throw "the program loads DLLs from its own folder" }
& $run record check/planted.mp4 --seconds 2 | Out-Host; if ($LASTEXITCODE) { throw "the program loads DLLs from its own folder while it works" }
"package verified"
