# Runs inside the emulated machine. Writes ok, crash or a reason to /mnt/out/verdict.
say() { echo "$1" > /mnt/out/verdict; exit 0; }
grep -m1 'model name' /proc/cpuinfo
for f in avx avx2 bmi1 bmi2; do grep -qw $f /proc/cpuinfo && echo -n "$f yes  " || echo -n "$f no  "; done; echo
mkdir -p /tmp/run && cp /mnt/out/Bloodstream.exe /mnt/out/scene.json /tmp/run && cd /tmp/run
export DISPLAY=:7 WINEPREFIX=/tmp/wine WINEDLLOVERRIDES="mscoree,mshtml=" WINEDEBUG=-all
Xvfb :7 -screen 0 1280x800x24 >/dev/null 2>&1 & sleep 3
timeout 300 wineboot -i >/dev/null 2>&1
WINEDEBUG=+seh timeout 200 wine ./Bloodstream.exe devices > devices.txt 2>&1; code=$?
if grep -q 'code=c000001d' devices.txt; then
  a=$(grep -m1 -o 'code=c000001d.*ip=[0-9a-f]*' devices.txt | sed 's/.*ip=//'); echo "0xC000001D at $a, exit $code"
  say crash
fi
[ $code = 0 ] || { tail -5 devices.txt; say "devices: exit $code"; }
grep -a '^processor' devices.txt
# The whole engine without an encoder: sources, compositor, audio chain and preview. Every pixel is drawn by an
# emulated processor, so the first picture takes a while.
timeout 260 wine ./Bloodstream.exe probe scene.json --at 160,90 --seconds 45 > probe.txt 2>/dev/null || say "probe: exit $?"
tr -d '\r' < probe.txt
tr '\t' ' ' < probe.txt | grep -q 'color 200,16,46' || say "probe: the red source did not show"
say ok
