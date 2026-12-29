#!/usr/bin/env python3
"""Muxes real H.264/AAC through `mux` in every format and lets ffmpeg judge the result.

usage: verify.py MUXCHECK_BINARY [WORK_DIR]      (needs ffmpeg with libx264, and ffprobe)

For each clip and format: codec, size, frame rate, duration, frame count and colour tags must be right, every
packet must keep its presentation time, decoded pictures must equal the source's, and decoding must report
no errors. Matroska and fragmented MP4 must also decode when cut at 70 %.
"""
import json
import os
import subprocess
import sys
import tempfile

MUX = os.path.abspath(sys.argv[1])
WORK = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="muxcheck-")
EXT = {"mp4": "mp4", "fmp4": "mp4", "mkv": "mkv", "flv": "flv"}
# Timestamps are whole milliseconds in Matroska and FLV.
SLACK = {"mp4": 1e-5, "fmp4": 1e-5, "mkv": 0.00101, "flv": 0.00101}
failures = []


def run(*args):
    done = subprocess.run(args, capture_output=True, text=True)
    return done.stdout, done.stderr.strip(), done.returncode


def ffmpeg(*args):
    out, err, code = run("ffmpeg", "-v", "error", "-y", *args)
    if code or err:
        sys.exit(f"ffmpeg {' '.join(args)}: {err}")
    return out


def path(name):
    return os.path.join(WORK, name)


def make_video(name, size, rate, seconds, bframes, gop, shift=lambda i, pts: 0):
    """Encodes a clip. `shift` moves frame times (in 1/90000 s) to imitate pauses and dropped frames."""
    src = path(name + ".src.mp4")
    ffmpeg("-f", "lavfi", "-i", f"testsrc2=size={size}:rate={rate}", "-t", str(seconds), "-c:v", "libx264",
           "-preset", "veryfast", "-pix_fmt", "yuv420p", "-g", str(gop), "-bf", str(bframes),
           "-x264-params", "scenecut=0:b-adapt=0", "-video_track_timescale", "90000", src)
    ffmpeg("-i", src, "-c", "copy", "-bsf:v", "h264_mp4toannexb,h264_metadata=aud=insert", "-f", "h264", path(name + ".h264"))
    out, _, _ = run("ffprobe", "-v", "error", "-select_streams", "v", "-show_entries", "packet=pts,dts,flags", "-of", "csv=p=0", src)
    times = []
    with open(path(name + ".times"), "w") as f:
        for i, line in enumerate(out.split()):
            pts, dts, flags = line.split(",")[:3]
            move = shift(i, int(pts))
            times.append((int(pts) + move) / 90000)
            f.write(f"{int(pts) + move},{int(dts) + move},{flags}\n")
    w, h = size.split("x")
    num, den = (str(rate).split("/") + ["1"])[:2]
    return {"name": name, "w": w, "h": h, "num": num, "den": den, "pts": times, "md5": frame_hashes(src)}


def make_audio(name, rate, seconds):
    ffmpeg("-f", "lavfi", "-i", f"sine=440:sample_rate={rate}", "-t", str(seconds), "-ac", "2", "-c:a", "aac",
           "-b:a", "160k", "-f", "adts", path(name + ".aac"))
    out, _, _ = run("ffprobe", "-v", "error", "-count_packets", "-show_entries", "stream=nb_read_packets", "-of", "csv=p=0", path(name + ".aac"))
    return {"name": name, "rate": rate, "count": int(out)}


def frame_hashes(file):
    out, _, _ = run("ffmpeg", "-v", "error", "-i", file, "-map", "0:v", "-fps_mode", "passthrough", "-f", "framemd5", "-")
    return [line.split(",")[-1].strip() for line in out.splitlines() if not line.startswith("#")]


def expect(label, what, got, want, ok=None):
    if not (got == want if ok is None else ok):
        failures.append(f"{label}: {what} is {got}, expected {want}")


def mux(kind, video, audio, repeat=1):
    out = path(f"{video['name'] if video else 'none'}-{audio['name'] if audio else 'none'}-{kind}.{EXT[kind]}")
    v = video or {"w": 0, "h": 0, "num": 30, "den": 1}
    _, err, code = run(MUX, kind, out, str(v["w"]), str(v["h"]), str(v["num"]), str(v["den"]),
                       path(video["name"] + ".h264") if video else "-", path(video["name"] + ".times") if video else "-",
                       path(audio["name"] + ".aac") if audio else "-", str(repeat))
    if code:
        failures.append(f"{out}: muxcheck failed: {err}")
    return out


def probe(file, *extra):
    out, err, _ = run("ffprobe", "-v", "error", *extra, "-show_streams", "-show_format", "-show_packets", "-of", "json", file)
    return json.loads(out), err


def check(kind, video, audio, constant_rate=True):
    file = mux(kind, video, audio)
    label = os.path.basename(file)
    info, err = probe(file, "-count_frames")
    expect(label, "ffprobe stderr", err, "")
    _, err, code = run("ffmpeg", "-v", "error", "-xerror", "-i", file, "-f", "null", "-")
    expect(label, "decode", (err, code), ("", 0))
    streams = {s["codec_type"]: s for s in info["streams"]}
    expect(label, "tracks", sorted(streams), sorted(k for k, on in (("video", video), ("audio", audio)) if on))
    end = 0.0
    lead = 0.0
    if video:
        s = streams["video"]
        expect(label, "codec", (s["codec_name"], s["width"], s["height"]), ("h264", int(video["w"]), int(video["h"])))
        expect(label, "colour", (s.get("color_range"), s.get("color_space")), ("tv", "bt709"),
               True if kind == "flv" else None)
        if constant_rate:
            expect(label, "frame rate", s["r_frame_rate"], f"{video['num']}/{video['den']}")
        expect(label, "video frames", int(s["nb_read_frames"]), len(video["pts"]))
        got = [float(p["pts_time"]) for p in info["packets"] if p["codec_type"] == "video"]
        # FLV cannot hold negative decode times: the tool moves the whole clip, which is not an error.
        lead = got[0] - video["pts"][0] if kind == "flv" else 0.0
        worst = max(abs(a - lead - b) for a, b in zip(got, video["pts"]))
        expect(label, "worst video time error", worst, "small", worst <= SLACK[kind])
        expect(label, "decoded pictures match", frame_hashes(file) == video["md5"], True)
        end = max(video["pts"]) + int(video["den"]) / int(video["num"])
    if audio:
        s = streams["audio"]
        expect(label, "audio", (s["codec_name"], s["profile"], int(s["sample_rate"]), s["channels"]), ("aac", "LC", audio["rate"], 2))
        got = [float(p["pts_time"]) for p in info["packets"] if p["codec_type"] == "audio"]
        expect(label, "audio packets", len(got), audio["count"])
        worst = max(abs(a - lead - i * 1024 / audio["rate"]) for i, a in enumerate(got))
        expect(label, "worst audio time error", worst, "small", worst <= SLACK[kind] + 1 / audio["rate"])
        end = max(end, audio["count"] * 1024 / audio["rate"])
    # ffprobe takes the last tag time as the end of an FLV, short by one frame and the B-frame delay.
    slack = 0.005 if kind != "flv" else 0.05 if audio else 0.11
    duration = float(info["format"]["duration"]) - (float(info["format"]["start_time"]) if kind == "flv" else 0)
    expect(label, "duration", duration, round(end, 3), abs(duration - end) < slack)
    print("checked", label)
    return file


def check_truncated(file, fps, whole_frames):
    cut = file.replace(".", "-cut.")
    data = open(file, "rb").read()
    open(cut, "wb").write(data[: len(data) * 7 // 10])
    info, _ = probe(cut, "-count_frames")
    frames = {s["codec_type"]: int(s.get("nb_read_frames", 0)) for s in info["streams"]}
    label = os.path.basename(cut)
    # A 2 second GOP may be lost at the cut in fragmented MP4, nothing before it.
    floor = int(whole_frames * 0.65) - 2 * fps
    expect(label, "video frames after the cut", frames.get("video"), f">= {floor}", frames.get("video", 0) >= floor)
    expect(label, "audio frames after the cut", frames.get("audio"), "> 0", frames.get("audio", 0) > 0)
    expect(label, "pictures before the cut", frame_hashes(cut)[:floor] == frame_hashes(file)[:floor], True)
    print("checked", label, frames)


def main():
    pause = lambda i, pts: 135000 if i >= 60 else 0
    # Every tenth frame comes late, as after a dropped frame.
    drops = lambda i, pts: 3000 * (pts // 30000)
    a48, a44 = make_audio("a48", 48000, 6), make_audio("a44", 44100, 6)
    p30 = make_video("p30", "1280x720", 30, 6, 0, 60)
    p30b = make_video("p30b", "1280x720", 30, 6, 2, 60)
    p60 = make_video("p60", "1920x1080", 60, 5, 0, 120)
    p60b = make_video("p60b", "1920x1080", 60, 5, 3, 120)
    ntsc = make_video("ntsc", "1280x720", "30000/1001", 6, 2, 60)
    paused = make_video("paused", "1280x720", 30, 6, 0, 30, pause)
    dropped = make_video("dropped", "1280x720", 30, 6, 0, 60, drops)
    late = make_video("late", "1280x720", 30, 4, 2, 60, lambda i, pts: 45000)
    for kind in EXT:
        for video, audio in ((p30, a48), (p30b, a48), (p60, a44), (p60b, a48), (ntsc, a48), (p30b, None)):
            file = check(kind, video, audio)
            if kind in ("mkv", "fmp4") and video in (p30b, p60) and audio:
                check_truncated(file, int(video["num"]), len(video["pts"]))
        for video in (paused, dropped, late):
            check(kind, video, a48, constant_rate=False)
        check(kind, None, a48)
    print(f"{len(failures)} failures")
    for f in failures:
        print("FAIL", f)
    sys.exit(1 if failures else 0)


main()
