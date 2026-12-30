# Testing

Three layers, kept apart on purpose. A green run of one says nothing about the next.

## 1. Pure logic, no desktop (every push, Linux and Windows compilers)

`blood test <package>`: editor geometry, snapping, undo, transitions, saved projects, audio filters, meters, containers, the RTMP client, the pause clock, global shortcuts, and the interface driven without a window. Several use random inputs with a hundred or more cases.

`tools/muxcheck/verify.py` writes files with every container and lets ffprobe and ffmpeg judge them.

## 2. The real program on a real Windows desktop (every push)

A GitHub `windows-2025` machine: Windows Server 2025, 2 virtual CPUs, **no graphics card, sound card or camera**. Direct3D runs in software there.

| Script | What it proves |
|---|---|
| `tools/ci/record.ps1` | Records the moving desktop through both capture paths to MP4, fragmented MP4 and MKV, with a pause, and kills one recording. ffprobe checks codec, size, length and audio track; every frame is decoded; frames must differ |
| `tools/ci/sources.py` | Display color, transparency, image, playing video, Unicode text and window capture, by the color of their pixels in the recording. The sound of the video has to start and stop with its picture |
| `tools/ci/stream.ps1` | Streams to a local RTMP server and through TLS, and refuses a certificate nobody trusts |
| `tools/ci/studio.ps1` | Drives the window with a real mouse and keyboard: record, menus, scenes, drag, undo, settings, stop, close; adds a picture through the file dialog and a typed text; then checks the saved project and the file |
| `tools/ci/package.ps1` | The zip: the unpacked program records, and it needs no DLL a clean Windows lacks |
| `tools/ci/soak.py` | On request: ten minutes with every output on, watching memory and the length of sound and picture |

`tools/ci/monkey.py` clicks, drags and types at random. On the Linux development host 1,700 random actions in three runs caused no crash.

Commits after `95c820c` have not run on Windows yet.

Wine runs the Windows build too, with Direct3D 11 in software: `probe` confirmed colors, pictures and the chroma key there. Wine has no H.264 encoder, and its video reader does not work with this code.

## 3. Real hardware: **barely started**

On 29 December 2026 the 0.1.0 download opened on one Windows 11 PC with an AMD card and 125% display scaling: the preview ran at 60 of 60 fps with 0 dropped and 4% CPU, and AMD's encoder was selected. No recording from that PC has been checked yet.

These have code and, where possible, partial checks, but nobody has seen them work on hardware:

- NVENC, AMF or Quick Sync encoding
- Desktop audio (a check through Wine confirmed microphone capture levels only)
- Webcams
- More than one monitor, HDR
- Long sessions at 1080p60

### Checklist for a real PC

1. `& "./Bloodstream.exe" devices | Out-Host` lists your graphics card, monitors, cameras, microphones and encoders.
2. `& "./Bloodstream.exe" levels 20 | Out-Host` prints rising levels while you talk and while music plays.
3. Record a minute at 1080p60. The status bar should stay at 60 fps with 0 dropped, and name a hardware encoder.
4. `python tools/ci/sync.py "Bloodstream.exe" out` plays flashes with beeps, records them and prints how far sound and picture are apart. It needs Python and FFmpeg.
5. Add the webcam, a second monitor and a window; cover the window with another.

Streaming was only ever tested against servers on the same machine. Nothing was broadcast to Twitch or YouTube.
