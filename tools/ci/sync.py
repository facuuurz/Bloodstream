"""Plays a clip that flashes and beeps together, records screen and desktop audio, and measures how far apart they land.

usage: python sync.py EXE OUTDIR   (needs an audio output device, so CI cannot run it)
"""
import array, os, subprocess, sys, time

exe, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
os.makedirs(out, exist_ok=True)
clip, rec = os.path.join(out, "beep.mp4"), os.path.join(out, "sync.mp4")
# White for 0.2 s every second, with a 1 kHz tone at exactly the same time.
subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=black:s=640x360:r=60:d=20,format=gray,geq=lum='if(lt(mod(T,1),0.2),255,0)'",
                "-f", "lavfi", "-i", "aevalsrc='if(lt(mod(t,1),0.2),0.5*sin(6283.185*t),0)':s=48000:d=20", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", clip], check=True)
play = subprocess.Popen(["ffplay", "-v", "error", "-autoexit", "-alwaysontop", "-left", "300", "-top", "200", clip])
time.sleep(4)
r = subprocess.run([exe, "record", rec, "--seconds", "10", "--fps", "60"], capture_output=True, text=True, errors="replace")
play.kill(); print(r.stdout.strip())
if r.returncode: sys.exit("recording failed")
a = array.array("h", subprocess.run(["ffmpeg", "-v", "error", "-i", rec, "-ac", "1", "-ar", "48000", "-af", "aresample=async=1:first_pts=0", "-f", "s16le", "-"], capture_output=True, check=True).stdout)
peak = max(map(abs, a)) if a else 0
print(f"audio peak {peak / 32768:.3f}")
if peak < 1000: sys.exit("the desktop audio is silent")
beeps, quiet = [], 48000
for i, x in enumerate(a):
    if abs(x) > peak * .3:
        if quiet > 14400: beeps.append(i / 48000)
        quiet = 0
    else: quiet += 1
info = subprocess.run(["ffprobe", "-v", "error", "-f", "lavfi", "-i", "movie=" + os.path.basename(rec) + ",crop=200:100:in_w*0.28:in_h*0.33,signalstats", "-show_entries", "frame=pts_time:frame_tags=lavfi.signalstats.YAVG", "-of", "csv=p=0"], capture_output=True, text=True, cwd=out, check=True).stdout
flashes, dark = [], True
for line in info.split():
    f = line.split(",")
    t, y = float(f[0]), float(f[1])
    if dark and y > 120: flashes.append(t)
    dark = y < 70 if not dark else y <= 120
print("beeps  ", [round(x, 3) for x in beeps]); print("flashes", [round(x, 3) for x in flashes])
gaps = sorted(min(((b - f) * 1000 for b in beeps), key=abs) for f in flashes if 1 < f < 9)
if len(gaps) < 4: sys.exit("too few flashes were recorded to judge")
mid = gaps[len(gaps) // 2]
print(f"audio lands {mid:+.0f} ms from the picture (median of {len(gaps)}, {gaps[0]:+.0f} to {gaps[-1]:+.0f})")
if abs(mid) > 120: sys.exit("audio and picture are too far apart")
print("audio sync verified")
