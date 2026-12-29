"""Records, streams to nowhere and keeps a replay buffer for a while, watching memory. usage: python soak.py EXE OUTDIR SECONDS"""
import os, subprocess, sys, time

exe, out, secs = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]), int(sys.argv[3])
os.makedirs(out, exist_ok=True); rec = os.path.join(out, "soak.mkv")
p = subprocess.Popen([exe, "record", rec, "--container", "mkv", "--seconds", str(secs), "--replay", "30", "--fx", "--fps", "30", *sys.argv[4:]], stdout=subprocess.PIPE, text=True)
def rss():
    if os.name == "nt": return int(subprocess.run(["powershell", "-NoProfile", "-c", f"(Get-Process -Id {p.pid}).PrivateMemorySize64"], capture_output=True, text=True).stdout or 0) / 1048576
    return int(open(f"/proc/{p.pid}/statm").read().split()[1]) * 4096 / 1048576
seen = []; time.sleep(40) # let the replay buffer fill
while p.poll() is None:
    try: seen.append(rss())
    except Exception: break
    time.sleep(10)
print(p.stdout.read().strip()); seen = [m for m in seen if m > 1][:-1]
print("memory MB:", " ".join(f"{m:.0f}" for m in seen))
if p.returncode: sys.exit("recording failed")
n = subprocess.run(["ffprobe", "-v", "error", "-count_packets", "-select_streams", "v", "-show_entries", "stream=nb_read_packets", "-of", "csv=p=0", rec], capture_output=True, text=True).stdout.strip()
d = [float(subprocess.run(["ffprobe", "-v", "error", "-select_streams", s, "-show_entries", "packet=pts_time", "-of", "csv=p=0", rec], capture_output=True, text=True).stdout.split()[-1].strip(",")) for s in ("v", "a")]
print(f"video packets {n}  last picture {d[0]:.2f} s  last sound {d[1]:.2f} s")
os.remove(rec)
half = len(seen) // 2; a, b = sum(seen[:half]) / half, sum(seen[half:]) / (len(seen) - half)
print(f"first half {a:.1f} MB, second half {b:.1f} MB")
if b > a * 1.08 + 4: sys.exit("memory keeps growing")
if abs(d[0] - d[1]) > .3: sys.exit("sound and picture end apart")
print("soak verified")
