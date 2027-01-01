# Bloodstream

A native recording and streaming studio for Windows, written in [Blood](https://github.com/anomalyco/blood). No Electron or browser runtime.

**[Download Bloodstream v0.1.3 (preview) for Windows x64](https://github.com/facuuurz/Bloodstream/releases/download/v0.1.3/Bloodstream-0.1.3-windows-x64.zip)** · [Release notes and SHA-256](https://github.com/facuuurz/Bloodstream/releases/tag/v0.1.3)

Bloodstream was previously called Blood OBS. The screenshots and demos below show that earlier build.

Existing scenes and settings stay in `%APPDATA%\Blood OBS` on Windows. The new executable is `Bloodstream.exe`. Close the previous version before starting it.

![The studio](assets/studio.png)

Watch the [29-second launch video](launch/blood-obs-launch.mp4) or a [step-by-step demo](launch/blood-obs-demo.mp4).

## What it does

- **Capture** displays, windows or a region you draw. Add webcams, images, looping videos, text in any font and colors, and correct their brightness, contrast and saturation.
- **Arrange** by dragging: resize, crop, rotate, flip, round the corners, snap to guides, undo everything.
- **Remove green or blue screens** behind a webcam, picture or video.
- **Switch scenes** with cut, fade, slide or zoom. Studio mode shows the next scene before it goes on air.
- **Mix audio** with noise suppression, gate, compressor, limiter, delay and live meters.
- **Record** H.264 and AAC to MP4, fragmented MP4 or MKV. Pause and resume. A recording cut off by a crash still plays, up to its last two seconds; in the 0.1.0 download that holds for "MP4, crash-safe" and MKV only.
- **Stream** over RTMP or RTMPS to Twitch, YouTube or your own server, with reconnection.
- **Save what just happened** with a replay buffer of up to 60 seconds.
- **Make screen videos look good**: zoom to clicks, cursor highlight, click ripples, shortcut labels.
- **Keep profiles** for recording, streaming and vertical video, and choose your own shortcuts.
- **Test before going live**, and see where frames get lost and what to do about it.
- **Go vertical** with a 9:16 canvas and layouts for Shorts, Reels and TikTok.

| Add a source | Vertical canvas |
|---|---|
| ![Add a source](assets/sources.png) | ![Vertical canvas](assets/vertical.png) |

## Get it

[Download Bloodstream v0.1.3 (preview) for Windows x64](https://github.com/facuuurz/Bloodstream/releases/download/v0.1.3/Bloodstream-0.1.3-windows-x64.zip). Extract the ZIP and run `Bloodstream.exe` on Windows 10 (1903+) or Windows 11. Versions 0.1.1 and 0.1.2 need a processor with AVX2 (Intel Haswell from 2013, AMD Ryzen); from 0.1.3 on any 64-bit processor will do. The app is unsigned and Windows SmartScreen may show a warning. `SHA256SUMS.txt` next to it verifies the download.

To build it yourself, see [BUILD.md](BUILD.md).

## Is it safe?

Releases are built by GitHub from this code, and from 0.1.3 on you can [check that yourself](SECURITY.md). No telemetry, no administrator rights, no connection to anything but the streaming server you enter. The program is not signed yet, so Windows and some virus scanners may warn about it; [SECURITY.md](SECURITY.md) says why and what to do.

## Shortcuts

Settings > Shortcuts changes them.

| | |
|---|---|
| Ctrl + R, Ctrl + P | Record or stop, pause or resume |
| Ctrl + B | Save the replay buffer |
| Ctrl + M | Mute or unmute microphones |
| Ctrl + 1 to 9 | Switch scene |
| Ctrl + Alt + R, P, B, M, 1 to 9 | The same while another program is in front |
| Alt while dragging a handle | Crop |
| Ctrl + mouse wheel on the picture | Zoom the canvas |

## From the command line

From the extracted folder, open PowerShell and run the following commands.

```powershell
& "./Bloodstream.exe" record clip.mp4 --seconds 10 --size 1920x1080 --fps 60 | Out-Host
& "./Bloodstream.exe" devices | Out-Host
& "./Bloodstream.exe" doctor | Out-Host
```

`doctor` tries every video encoder of the PC and saves a report, `bloodstream-doctor.txt`, without keys, addresses or window names. Please attach it when you report a problem.

`| Out-Host` makes PowerShell wait for the program to finish.

## How it is built

About 10,300 lines of Blood hold the editor, engine, audio chain, containers, RTMP client and interface. About 2,200 lines of C call the Windows APIs Blood cannot reach yet: capture, Direct3D 11, Media Foundation, WASAPI. [ARCHITECTURE.md](ARCHITECTURE.md) explains the split.

## Known limits

- Hardware encoding (NVENC, AMF, Quick Sync) goes through Windows and works on one PC with an AMD Radeon since 0.1.2; 0.1.1 recorded sound without picture there. NVIDIA and Intel cards have not been tried. Each encoder is tested before use, and another one takes over if it fails.
- The author tested the microphone, webcam and live streaming on the previous Windows 11 build. The MVP was tested on Windows Server with local streaming endpoints. Check your devices before going live.
- No HDR, no game capture for exclusive full screen, no browser source, no plug-ins.
- Blood is a pre-alpha language, pinned here to version 0.0.26.

[What is tested and how](TESTING.md) · [Measurements](BENCHMARKS.md) · [Roadmap](ROADMAP.md) · [Research](RESEARCH.md) · [Changelog](CHANGELOG.md) · [Third-party notices](THIRD_PARTY_NOTICES.md)

## License

[MIT](LICENSE): use it, change it, share it and sell it, as long as the copyright notice stays. What it contains from others is in the [third-party notices](THIRD_PARTY_NOTICES.md).

Bloodstream is an independent project. It shares no code with OBS Studio and is not affiliated with or endorsed by the OBS Project.
