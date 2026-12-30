"""Films the real studio window on Windows for the demo material, one screenshot per step.

usage: python film.py EXE OUTDIR      needs Pillow and ffmpeg. Changes the wallpaper: meant for a throwaway machine.

A machine without a graphics card draws a few pictures a second, so the pointer moves a little, the window catches up,
and one picture is taken. Played at 30 pictures a second that gives smooth footage of what the program really drew.
Pointer positions go to a .json next to each clip, because screenshots leave the pointer out.
"""
import ctypes as C, ctypes.wintypes as WT, json, os, subprocess, sys, time
from PIL import ImageGrab

exe, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); os.makedirs(out, exist_ok=True)
art = os.path.join(os.path.dirname(os.path.abspath(__file__)), "art")
u = C.windll.user32; u.SetProcessDPIAware()
u.FindWindowW.restype = WT.HWND; u.FindWindowW.argtypes = [WT.LPCWSTR, WT.LPCWSTR]
u.ClientToScreen.argtypes = [WT.HWND, C.POINTER(WT.POINT)]; u.GetClientRect.argtypes = [WT.HWND, C.POINTER(WT.RECT)]
for f in ("ShowWindow", "SetForegroundWindow", "PostMessageW"): getattr(u, f).argtypes = None
home = os.path.join(out, "home"); os.makedirs(home, exist_ok=True)

# --- a tidy desktop ---
ENUM = C.WINFUNCTYPE(C.c_bool, WT.HWND, WT.LPARAM)
def tidy(h, _):
    b = C.create_unicode_buffer(200); u.GetClassNameW(WT.HWND(h), b, 200)
    if u.IsWindowVisible(WT.HWND(h)) and b.value in ("ConsoleWindowClass", "CASCADIA_HOSTING_WINDOW_CLASS", "CabinetWClass"): u.ShowWindow(WT.HWND(h), 6)
    return True
u.EnumWindows(ENUM(tidy), 0)
u.SystemParametersInfoW(20, 0, os.path.join(art, "wall.jpg"), 3)
prog = u.FindWindowW("Progman", None); view = [None]
def icons(h, _):
    v = u.FindWindowExW(WT.HWND(h), None, "SHELLDLL_DefView", None)
    if v: view[0] = v
    return True
u.FindWindowExW.restype = WT.HWND; u.EnumWindows(ENUM(icons), 0)
if view[0]:
    lv = u.FindWindowExW(WT.HWND(view[0]), None, "SysListView32", None)
    if lv: u.ShowWindow(WT.HWND(lv), 0)

# --- the project ---
W, H = 1920, 1080
def item(i, name, source, x, y, w, h, native, **k):
    return {"id": i, "name": name, "source": source, "opacity": 1.0, "radius": 0.0, "visible": True, "locked": False,
            "transform": {"cx": x + w / 2, "cy": y + h / 2, "w": w, "h": h, "rot": 0.0, "flip_h": False, "flip_v": False},
            "crop": {"l": 0, "t": 0, "r": 0, "b": 0}, "native_w": native[0], "native_h": native[1], **k}
disp = {"type": "display", "monitor": "", "cursor": True}
moon, wall, still = ({"type": t, "path": os.path.join(art, n), **k} for t, n, k in (("media", "moon.mp4", {"looped": True}), ("image", "wall.jpg", {}), ("image", "still.jpg", {})))
def text(s, c, z): return {"type": "text", "text": s, "font": "Georgia", "size": z, "color": c}
scenes = [
    {"id": 1, "name": "Blood moon", "hotkey": 0, "items": [item(11, "Blood moon", moon, 0, 0, W, H, (1280, 720), locked=True), item(12, "Title", text("Blood moon", "#FFFFFFFF", 150), 120, 760, 0, 0, (0, 0))]},
    {"id": 2, "name": "Desktop", "hotkey": 0, "items": [item(21, "Backdrop", still, 0, 0, W, H, (1920, 1080), locked=True), item(22, "Display", disp, 192, 108, 1536, 864, (1920, 1080), radius=28.0)]},
    {"id": 3, "name": "Be right back", "hotkey": 0, "items": [item(31, "Backdrop", wall, 0, 0, W, H, (1920, 1080), locked=True), item(32, "Text", text("Be right back", "#FFFFFFFF", 200), 300, 430, 0, 0, (0, 0))]},
    {"id": 4, "name": "Mirror", "hotkey": 0, "items": [item(41, "Display", disp, 0, 0, W, H, (1920, 1080))]}]
proj = {"schema": 1, "name": "Launch night", "canvas_w": W, "canvas_h": H, "program": 1, "preview": 1, "studio_mode": False, "transition": {"kind": "zoom", "ms": 2000},
        "scenes": scenes, "channels": [{"id": 51, "name": "Desktop audio", "kind": "desktop", "device": ""}, {"id": 52, "name": "Microphone", "kind": "mic", "device": ""}], "next_id": 100}
json.dump(proj, open(os.path.join(home, "project.json"), "w"))
json.dump({"schema": 1, "fps": 30, "out_w": 1280, "out_h": 720, "video_kbps": 8000, "cursor_fx": False}, open(os.path.join(home, "settings.json"), "w"))

p = subprocess.Popen([exe], env={**os.environ, "BLOOD_OBS_HOME": home}); h = None
while not h: time.sleep(.1); h = u.FindWindowW(None, "Bloodstream")
h = WT.HWND(h); time.sleep(3); u.ShowWindow(h, 3); u.SetForegroundWindow(h); time.sleep(5)
r = WT.RECT(); u.GetClientRect(h, C.byref(r)); CW, CH = r.right, r.bottom
o = WT.POINT(0, 0); u.ClientToScreen(h, C.byref(o))
print("client", CW, CH, "at", o.x, o.y)
dock = CH - 26 - 236
ph = CH - 46 - 236 - 26 - 48; pw = int(min(CW - 248 - 48, ph * 16 / 9)); ph = int(pw * 9 / 16)
px, py = (CW - 249 - pw) / 2, 47 + (CH - 46 - 236 - 26 - 3 - ph) / 2
json.dump({"origin": [o.x, o.y], "client": [CW, CH], "picture": [px, py, pw, ph]}, open(os.path.join(out, "layout.json"), "w"))
def on(x, y): return px + x * pw / W, py + y * ph / H  # canvas pixel to window point

# --- filming ---
pos = [CW / 2, CH / 2]; clip = None
def to(x, y): pos[:] = [x, y]; u.SetCursorPos(int(o.x + x), int(o.y + y))
def snap(wait=.3):
    global clip
    time.sleep(wait)
    if clip:
        im = ImageGrab.grab((0, 0, W, H)); clip["pipe"].stdin.write(im.convert("RGB").tobytes()); clip["at"].append([round(o.x + pos[0], 1), round(o.y + pos[1], 1), clip["down"]])
def start(name):
    global clip
    enc = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", "30", "-i", "-", "-c:v", "libx264", "-crf", "14", "-preset", "veryfast", "-pix_fmt", "yuv444p", os.path.join(out, name + ".mp4")], stdin=subprocess.PIPE)
    clip = {"name": name, "pipe": enc, "at": [], "down": False}
def stop():
    global clip
    clip["pipe"].stdin.close(); clip["pipe"].wait(); json.dump(clip["at"], open(os.path.join(out, clip["name"] + ".json"), "w"))
    print(clip["name"], len(clip["at"]), "pictures"); clip = None
def ease(t): return t * t * (3 - 2 * t)
def glide(x, y, n):
    x0, y0 = pos
    for i in range(1, n + 1): k = ease(i / n); to(x0 + (x - x0) * k, y0 + (y - y0) * k); snap()
def press(down):
    u.mouse_event(2 if down else 4, 0, 0, 0, 0)
    if clip: clip["down"] = down
def click(): press(True); snap(); snap(); press(False); snap()
def hold(n, wait=.12):
    for _ in range(n): snap(wait)
def still_png(name): ImageGrab.grab((0, 0, W, H)).save(os.path.join(out, name + ".png"))
def key(vk): u.keybd_event(vk, 0, 0, 0); time.sleep(.12); u.keybd_event(vk, 0, 2, 0); time.sleep(.6)
scene = lambda i: (90, dock + 1 + 38 + 16 + 34 * i)

to(CW * .55, CH * .3); hold(2); still_png("shot-main")
start("drag"); glide(*on(960, 545), 12); click(); press(True); snap(); glide(*on(640, 890), 26); hold(4); glide(*on(1180, 900), 22); hold(3); glide(*on(965, 880), 16); press(False); hold(8); stop()
still_png("shot-drag")
start("menu"); glide(330, dock + 19, 16); click(); hold(6)
for k in range(8): glide(CW / 2 - 60, CH / 2 - 141 + 46 * k, 4)
hold(3); stop(); still_png("shot-menu"); key(0x1B)
start("vertical"); glide(1769, 23, 12); press(True); snap(.05); press(False); hold(16, .2); stop(); still_png("shot-vertical")
to(1735, 23); u.mouse_event(2, 0, 0, 0, 0); time.sleep(.1); u.mouse_event(4, 0, 0, 0, 0); time.sleep(3)
start("scenes")
for i in (1, 2, 0): glide(*scene(i), 8); press(True); snap(.05); press(False); hold(26, 0); hold(4)
stop()
to(*scene(1)); u.mouse_event(2, 0, 0, 0, 0); time.sleep(.1); u.mouse_event(4, 0, 0, 0, 0); time.sleep(5); still_png("shot-desktop")
start("mirror")
glide(*scene(3), 8); press(True); snap(.05); press(False); hold(30, 0); glide(CW * .5, CH * .32, 14); hold(20); stop(); still_png("shot-mirror")
start("record"); glide(CW - 150, dock + 33, 14); click(); hold(40, .1); click(); hold(24, .15); stop(); still_png("shot-saved")
start("settings"); glide(CW - 27, 23, 12); click(); hold(6)
for x in (-187, -124, -58): glide(CW / 2 + x, CH / 2 - 151, 7); click(); hold(5)
stop(); still_png("shot-settings"); key(0x1B)
u.PostMessageW(h, 0x10, 0, 0); p.wait(30)

# --- the program's own recording of the desktop, in real time, with its screen effects ---
json.dump({**proj, "canvas_w": 1280, "canvas_h": 720, "scenes": [{"id": 1, "name": "All", "hotkey": 0, "items": [{**item(2, "Display", disp, 0, 0, 1280, 720, (1920, 1080))}]}], "channels": []}, open(os.path.join(out, "fx.json"), "w"))
code = os.path.join(out, "main.blood"); open(code, "w").write(open(os.path.join(art, "..", "..", "..", "app", "main.blood")).read() + "\n" + open(os.path.join(art, "..", "..", "..", "engine", "cutter.blood")).read())
note = subprocess.Popen([sys.executable, os.path.join(art, "..", "editor.py"), code]); time.sleep(4)
rec = subprocess.Popen([exe, "record", os.path.join(out, "fx.mp4"), "--project", os.path.join(out, "fx.json"), "--seconds", "12", "--fps", "30", "--kbps", "12000", "--fx"])
time.sleep(2.5); at = [960, 900]
def fly(x, y, s):
    x0, y0 = at; t0 = time.time()
    while time.time() - t0 < s: k = ease((time.time() - t0) / s); u.SetCursorPos(int(x0 + (x - x0) * k), int(y0 + (y - y0) * k)); time.sleep(.008)
    at[:] = [x, y]
for x, y, s in ((620, 360, 1.0), (900, 460, 1.4), (1180, 640, 1.6)):
    fly(x, y, s); u.mouse_event(2, 0, 0, 0, 0); time.sleep(.09); u.mouse_event(4, 0, 0, 0, 0); time.sleep(.7)
u.keybd_event(0x11, 0, 0, 0); u.keybd_event(0x43, 0, 0, 0); time.sleep(.2); u.keybd_event(0x43, 0, 2, 0); u.keybd_event(0x11, 0, 2, 0)
rec.wait(60); note.kill()
for f in ("main.blood", "fx.json"): os.remove(os.path.join(out, f))
print("filmed")
