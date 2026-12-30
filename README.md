<p align="center"><img src="assets/cover.jpg" alt="Blood OBS" width="100%"></p>

# Blood OBS

A native recording and streaming studio for Windows, written in [Blood](https://github.com/anomalyco/blood). One 3.1 MB executable. No Electron, no browser inside, no runtime to install.

<p align="center"><a href="https://github.com/facuuurz/Blood-OBS/raw/main/release/Blood-OBS-0.1.0-windows-x64.zip"><img src="assets/download.svg" alt="Download for Windows" height="64"></a></p>

> **Preview.** The 0.1.0 download passed its automated tests on a Windows machine without a graphics card, sound card or camera. It has only just been opened on a first real PC, where the preview runs at 60 fps. See [Known limits](#known-limits).

![The studio](assets/studio.png)

Watch the [30-second launch video](launch/blood-obs-launch.mp4) or a [step-by-step demo](launch/blood-obs-demo.mp4).

## What it does

- **Capture** displays, windows or a region you draw. Add webcams, images, looping videos, text and colors.
- **Arrange** by dragging: resize, crop, rotate, flip, round the corners, snap to guides, undo everything.
- **Remove green or blue screens** behind a webcam, picture or video.
- **Switch scenes** with cut, fade, slide or zoom. Studio mode shows the next scene before it goes on air.
- **Mix audio** with noise suppression, gate, compressor, limiter and live meters.
- **Record** H.264 and AAC to MP4, fragmented MP4 or MKV. Pause and resume. A recording cut off by a crash still plays, up to its last two seconds; in the 0.1.0 download that holds for "MP4, crash-safe" and MKV only.
- **Stream** over RTMP or RTMPS to Twitch, YouTube or your own server, with reconnection.
- **Save what just happened** with a replay buffer of up to 60 seconds.
- **Make screen videos look good**: zoom to clicks, cursor highlight, click ripples, shortcut labels.
- **Go vertical** with a 9:16 canvas and layouts for Shorts, Reels and TikTok.

| Add a source | Vertical canvas |
|---|---|
| ![Add a source](assets/sources.png) | ![Vertical canvas](assets/vertical.png) |

## Get it

Download [Blood-OBS-0.1.0-windows-x64.zip](https://github.com/facuuurz/Blood-OBS/raw/main/release/Blood-OBS-0.1.0-windows-x64.zip), unpack it and run `Blood OBS.exe`. It needs Windows 10 (1903) or later on x64. The program is not signed, so SmartScreen will ask before the first run.

To build it yourself, see [BUILD.md](BUILD.md).

## Shortcuts

| | |
|---|---|
| Ctrl + R, Ctrl + P | Record or stop, pause or resume |
| Ctrl + B | Save the replay buffer |
| Ctrl + 1 to 9 | Switch scene |
| Ctrl + Alt + R, P, B, 1 to 9 | The same while another program is in front |
| Alt while dragging a handle | Crop |
| Ctrl + mouse wheel on the picture | Zoom the canvas |

## From the command line

```powershell
& "./Blood OBS.exe" record clip.mp4 --seconds 10 --size 1920x1080 --fps 60 | Out-Host
& "./Blood OBS.exe" devices | Out-Host
```

`| Out-Host` makes PowerShell wait for the program to finish.

## How it is built

About 9,300 lines of Blood hold the editor, engine, audio chain, containers, RTMP client and interface. About 1,800 lines of C call the Windows APIs Blood cannot reach yet: capture, Direct3D 11, Media Foundation, WASAPI. [ARCHITECTURE.md](ARCHITECTURE.md) explains the split.

## Known limits

- Hardware encoding (NVENC, AMF, Quick Sync) goes through Windows and has never been seen working on a real card. The status bar names the encoder in use.
- Desktop audio, microphones and webcams have not been tried on real Windows hardware.
- No HDR, no game capture for exclusive full screen, no browser source, no plug-ins.
- In the 0.1.0 download, video files play without their sound, and a recording freezes for as long as the computer sleeps. `main` fixes both, but those fixes have not run on Windows yet.
- Blood is a pre-alpha language, pinned here to version 0.0.26.

[What is tested and how](TESTING.md) · [Measurements](BENCHMARKS.md) · [Roadmap](ROADMAP.md) · [Research](RESEARCH.md) · [Changelog](CHANGELOG.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## License

[MIT](LICENSE): use it, change it, share it and sell it, as long as the copyright notice stays. What it contains from others is in the [third-party notices](THIRD_PARTY_NOTICES.md).

Blood OBS is an independent project. It shares no code with OBS Studio and is not affiliated with or endorsed by the OBS Project.
