# Testing

Three layers, kept apart on purpose. A green run of one says nothing about the next.

## 1. Pure logic, no desktop (every push, Linux and Windows compilers)

`blood test <package>`: editor geometry, snapping, undo, transitions, saved projects, audio filters, meters, containers, the RTMP client, the pause clock, global shortcuts, and the interface driven without a window. Several use random inputs with a hundred or more cases.

`tools/muxcheck/verify.py` writes files with every container and lets ffprobe and ffmpeg judge them.

## 2. The real program on a real Windows desktop (every push)

A GitHub `windows-2025` machine: Windows Server 2025, 2 virtual CPUs, **no graphics card, sound card or camera**. Direct3D runs in software there.

| Script | What it proves |
|---|---|
| `tools/ci/record.ps1` | Records the moving desktop through both capture paths to MP4, fragmented MP4 and MKV, with a pause, and kills one recording. ffprobe checks codec, size, length and audio track; every frame is decoded and must not be black; frames must differ. Media Foundation (`IMFSourceReader`) has to show the same number of pictures. Then `doctor`, a dump, and encoders that fail on purpose |
| `tools/ci/sources.py` | Display color, transparency, image, playing video, Unicode text and window capture, by the color of their pixels in the recording. The sound of the video has to start and stop with its picture |
| `tools/ci/stream.ps1` | Streams to a local RTMP server and through TLS: pictures that decode **and** sound, also when the encoder is already at work, after a lost connection and with failing encoders. A refusal shows its reason without the key. A certificate nobody trusts is refused |
| `tools/ci/studio.ps1` | Drives the window with a real mouse and keyboard: record, menus, scenes, drag, undo, settings, stop, close; adds a picture through the file dialog and a typed text; then checks the saved project and the file |
| `tools/ci/package.ps1` | The zip: the unpacked program records, and it needs no DLL a clean Windows lacks |
| `tools/ci/soak.py` | On request: ten minutes with every output on, watching memory and the length of sound and picture |

### Encoders that fail on purpose

This machine has only Microsoft's software encoder, so a green run says nothing about hardware ones. `BLOOD_OBS_FAULT` (tests only) adds an encoder that misbehaves as a bad driver would:

| Value | What it does | What has to happen |
|---|---|---|
| `header` | describes its stream with the header of another one | the file is right |
| `nokey` | never marks key frames and ignores requests for one | file and stream are right |
| `black` | encodes black pictures | the next encoder is used, with a message |
| `silent` | delivers nothing | the next encoder is used, with a message |
| `bare` | leaves SPS and PPS out of the video | the file is right |

`,all` makes every encoder fail, so nothing may start. `,late` begins after 90 frames, so the trial passes and the watch has to notice.

On 30 December 2026 the code of 0.1.1 and the new one ran against the same faults on Windows. With `header`, 0.1.1 wrote a file of 120 frames of which Media Foundation showed 10, all black, with the sound intact; with `nokey` and the replay buffer on, its stream said "live" at 0 kb/s and sent neither picture nor sound. The new code gave every frame in both cases. An ordinary 0.1.1 recording played in Media Foundation, so the container was not the cause.

`tools/ci/monkey.py` clicks, drags and types at random. On the Linux development host 1,700 random actions in three runs caused no crash.

Wine runs the Windows build too, with Direct3D 11 in software: `probe` confirmed colors, pictures and the chroma key there. Wine has no H.264 encoder, and its video reader does not work with this code.

## 3. Real hardware: **barely started**

On 29 December 2026 the 0.1.0 download opened on one Windows 11 PC with an AMD card and 125% display scaling: the preview ran at 60 of 60 fps with 0 dropped and 4% CPU, and AMD's encoder was selected. A recording made there with 0.1.1 had sound and no picture, and a stream had neither.

On 31 December 2026 the owner of that PC (Radeon Graphics, driver 32.0.21042.1001, Windows build 26300) ran 0.1.2: recordings have their picture, and `doctor` passes AMD's encoder at 720p30 and 1080p60 with 14 of 14 pictures right. It also shows the cause: the driver's header announces picture order type 2 and its video uses type 0. Those headers are now a unit test.

These have code and, where possible, partial checks, but nobody has seen them work on hardware:

- NVENC or Quick Sync encoding, and long recordings with AMF
- Desktop audio (a check through Wine confirmed microphone capture levels only)
- Webcams
- More than one monitor, HDR
- Long sessions at 1080p60

### Checklist for a real PC

1. `& "./Bloodstream.exe" doctor | Out-Host` says which encoders work and why others do not, and saves `bloodstream-doctor.txt`.
1. `& "./Bloodstream.exe" devices | Out-Host` lists your graphics card, monitors, cameras, microphones and encoders.
2. `& "./Bloodstream.exe" levels 20 | Out-Host` prints rising levels while you talk and while music plays.
3. Record a minute at 1080p60. The status bar should stay at 60 fps with 0 dropped, and name a hardware encoder.
4. `python tools/ci/sync.py "Bloodstream.exe" out` plays flashes with beeps, records them and prints how far sound and picture are apart. It needs Python and FFmpeg.
5. Add the webcam, a second monitor and a window; cover the window with another.

The automated tests stream only to servers on the same machine. On 31 December 2026 the owner of the AMD PC streamed to YouTube with 0.1.2 and reports that it worked. Twitch has not been tried.
