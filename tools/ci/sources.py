"""Records one scene with every kind of source that needs no hardware and checks the pixels of each one.

usage: python sources.py EXE OUTDIR [--window TITLE EXE]   (the window must be filled with pure blue)
"""
import array, json, os, subprocess, sys

exe, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
os.makedirs(out, exist_ok=True)
run = lambda *a: subprocess.run(a, check=True, capture_output=True).stdout
still = "png" if os.name == "nt" else "ppm" # the Linux development host reads only PPM
img, vid = os.path.join(out, "magenta é." + still), os.path.join(out, "clip.mp4")
run("ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=0xFF00FF:s=400x300", "-frames:v", "1", img)
# Two seconds of yellow then two of cyan: shows that the file plays, not just its first frame.
run("ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=0xFFFF00:s=640x360:r=30:d=2", "-f", "lavfi", "-i", "color=0x00FFFF:s=640x360:r=30:d=2",
    "-f", "lavfi", "-i", "sine=1000:r=44100:d=2,apad=whole_dur=4",
    "-filter_complex", "[0][1]concat=n=2[v]", "-map", "[v]", "-map", "2:a", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", vid) # the tone sounds only while the picture is yellow

W, H = 1280, 720
spots, items = {}, []
def add(name, source, x, y, w, h, native, want, **extra):
    items.append({"id": 10 + len(items), "name": name, "source": source, "opacity": 1.0, "radius": 0.0, "visible": True, "locked": False,
                  "transform": {"cx": x + w / 2, "cy": y + h / 2, "w": w, "h": h, "rot": 0.0, "flip_h": False, "flip_v": False},
                  "crop": {"l": 0, "t": 0, "r": 0, "b": 0}, "native_w": native[0], "native_h": native[1], **extra})
    if want: spots[name] = (x, y, w, h, want)

add("backdrop", {"type": "color", "color": "#202020FF"}, 0, 0, W, H, (0, 0), None)
add("color", {"type": "color", "color": "#00FF00FF"}, 40, 40, 300, 200, (0, 0), (0, 255, 0))
add("half opacity", {"type": "color", "color": "#FF0000FF"}, 360, 40, 200, 200, (0, 0), (144, 16, 16), opacity=0.5)
add("image", {"type": "image", "path": img}, 580, 40, 300, 225, (400, 300), (255, 0, 255))
# A green picture with a magenta square: green has to vanish, the square has to stay.
keyed = os.path.join(out, "keyed." + still)
run("ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=0x20C840:s=400x200", "-vf", "drawbox=x=200:w=200:color=0xE040E0:t=fill", "-frames:v", "1", keyed)
add("green gone", {"type": "image", "path": keyed}, 40, 500, 200, 200, (400, 200), (32, 32, 32), key="green", crop={"l": 0, "t": 0, "r": .5, "b": 0})
add("square stays", {"type": "image", "path": keyed}, 260, 500, 200, 200, (400, 200), (224, 64, 224), key="green", crop={"l": .5, "t": 0, "r": 0, "b": 0})
add("video", {"type": "media", "path": vid, "looped": True}, 900, 40, 320, 180, (640, 360), "changes")
add("text", {"type": "text", "text": "Blood ñ 你好", "font": "Segoe UI", "size": 96, "color": "#FFFFFFFF"}, 40, 300, 500, 110, (0, 0), "ink")
if "--window" in sys.argv:
    i = sys.argv.index("--window")
    add("window", {"type": "window", "title": sys.argv[i + 1], "exe": sys.argv[i + 2], "cursor": False}, 640, 300, 500, 300, (500, 300), (0, 0, 255))

proj = {"schema": 1, "name": "Sources", "canvas_w": W, "canvas_h": H, "program": 1, "preview": 1, "studio_mode": False, "transition": {"kind": "cut", "ms": 300},
        "scenes": [{"id": 1, "name": "All", "hotkey": 0, "items": items}], "channels": [], "next_id": 100}
path = os.path.join(out, "sources.json"); json.dump(proj, open(path, "w", encoding="utf-8"), ensure_ascii=False)
rec = os.path.join(out, "sources.mp4")
r = subprocess.run([exe, "record", rec, "--project", path, "--seconds", "6"], capture_output=True, text=True, encoding="utf-8", errors="replace", env={**os.environ, "BLOOD_OBS_TRACE": "1"})
print(r.stdout.strip(), r.stderr.strip())
if r.returncode: sys.exit("recording failed")

n = 6; raw = run("ffmpeg", "-v", "error", "-i", rec, "-vf", "fps=1", "-frames:v", str(n), "-pix_fmt", "rgb24", "-f", "rawvideo", "-")
frames = [raw[i * W * H * 3:(i + 1) * W * H * 3] for i in range(len(raw) // (W * H * 3))]
run("ffmpeg", "-v", "error", "-y", "-ss", "3", "-i", rec, "-frames:v", "1", os.path.join(out, "sources.png"))
def mean(f, x, y, w, h):
    s = [0, 0, 0]; c = 0
    for yy in range(int(y), int(y + h), 4):
        row = f[(yy * W + int(x)) * 3:(yy * W + int(x + w)) * 3]
        for k in range(3): s[k] += sum(row[k::12])
        c += len(row[0::12])
    return tuple(round(v / c) for v in s)
bad = 0
for name, (x, y, w, h, want) in spots.items():
    m = w * .15, h * .15
    seen = [mean(f, x + m[0], y + m[1], w - 2 * m[0], h - 2 * m[1]) for f in frames]
    if want == "changes": ok = any(s[0] > 200 and s[2] < 60 for s in seen) and any(s[2] > 200 and s[0] < 60 for s in seen)
    elif want == "ink": ok = 45 < seen[-1][0] < 200
    else: ok = all(abs(a - b) <= 14 for a, b in zip(seen[-1], want))
    bad += not ok
    print(f"{'ok ' if ok else 'BAD'} {name}: {seen if want == 'changes' else seen[-1]}" + ("" if ok else f" wanted {want}"))
# The video's own sound: a tone that must start and stop with the color, in every pass of the loop.
pcm = array.array("h", run("ffmpeg", "-v", "error", "-i", rec, "-ac", "1", "-ar", "8000", "-f", "s16le", "-")); step = 80
loud = [max(map(abs, pcm[i:i + step]), default=0) > 1200 for i in range(0, len(pcm) - step, step)] # 10 ms each
x, y, w, h, _ = spots["video"]; px = run("ffmpeg", "-v", "error", "-i", rec, "-vf", f"crop=16:16:{x + 40}:{y + 40},scale=1:1,fps=100", "-pix_fmt", "rgb24", "-f", "rawvideo", "-")
yellow = [px[i] > 128 for i in range(0, len(px), 3)]; edges = lambda v: [(i / 100, v[i]) for i in range(1, len(v)) if v[i] != v[i - 1]]
E1, E2 = edges(yellow), edges(loud); gaps = [min(((t2 - t) * 1000 for t2, s2 in E2 if s2 == s), key=abs, default=9999) for t, s in E1 if .5 < t < 5.5]
print("picture", E1, "\nsound  ", E2[:12], "\ngaps ms", [round(g) for g in gaps])
if os.name == "nt" and (not gaps or max(map(abs, gaps)) > 90): bad += 1; print("BAD sound of the video")
sys.exit(f"{bad} sources are wrong" if bad else print("all sources verified"))
