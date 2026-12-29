"""Clicks, drags, scrolls and types at random in the studio window until time runs out or the program dies.

usage: python monkey.py EXE HOME SECONDS [SEED]     Linux with xdotool, inside a private X server
"""
import os, random, subprocess, sys, time

exe, home, secs = sys.argv[1], sys.argv[2], int(sys.argv[3]); seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
r = random.Random(seed); os.makedirs(home, exist_ok=True); log = open(os.path.join(home, "log.txt"), "w")
p = subprocess.Popen([exe], env={**os.environ, "BLOOD_OBS_HOME": home}, stdout=log, stderr=log); time.sleep(4)
KEYS = ["ctrl+z", "ctrl+y", "ctrl+r", "ctrl+p", "ctrl+b", "ctrl+d", "ctrl+1", "ctrl+2", "ctrl+3", "ctrl+Return", "Delete", "Escape", "Escape", "Return", "Left", "Right", "Up", "Down", "ctrl+comma", "a", "9", "space", "BackSpace", "Tab"]
end, steps, trail = time.time() + secs, 0, []
while time.time() < end and p.poll() is None:
    x, y = (r.randrange(5, 1435), r.randrange(2, 895)) if r.random() < .55 else r.choice([(r.randrange(10, 460), r.randrange(640, 870)), (r.randrange(1200, 1435), r.randrange(640, 860)), (r.randrange(400, 1040), r.randrange(200, 700)), (r.randrange(1195, 1435), r.randrange(50, 620))])
    k = r.random()
    if k < .55: a = f"mousemove {x} {y} click 1"
    elif k < .72: a = f"mousemove {x} {y} mousedown 1 mousemove {r.randrange(1440)} {r.randrange(900)} mousemove {r.randrange(1440)} {r.randrange(900)} mouseup 1"
    elif k < .78: a = f"mousemove {x} {y} keydown {r.choice(['ctrl', 'alt', 'shift'])} click {r.choice([1, 4, 5])} keyup ctrl keyup alt keyup shift"
    elif k < .82: a = f"mousemove {x} {y} click {r.choice([3, 4, 5])}"
    else: a = f"key {r.choice(KEYS)}"
    trail.append(a); subprocess.run(["xdotool", *a.split()]); steps += 1; time.sleep(r.choice([.01, .03, .08, .2]))
if p.poll() is not None:
    log.close(); print(f"DIED after {steps} steps with code {p.returncode}, seed {seed}"); print("\n".join(trail[-12:]))
    print("\n".join(l for l in open(os.path.join(home, "log.txt"), errors="replace").read().splitlines() if "x264" not in l and "aac @" not in l)[-3000:]); sys.exit(1)
p.terminate(); p.wait(10); print(f"{steps} steps, still alive, seed {seed}")
