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
| `tools/ci/looks.py` | Color correction, the box behind a text and rolling text, by the pixels the program composes. Needs no encoder, so it runs under Wine too |
| `tools/ci/isa.py` | The program has no BMI, FMA, LZCNT or MOVBE instruction. 0.1.2 had 1,510 |
| `tools/ci/harden.py`, `promises.py` | DLLs come from system32 only; no function that SECURITY.md rules out, no unknown address, memory protections on. `package.ps1` also plants DLLs next to the program and starts it |
| `tools/ci/stream.ps1` | Streams to a local RTMP server and through TLS: pictures that decode **and** sound, also when the encoder is already at work, after a lost connection and with failing encoders. A refusal shows its reason without the key. A certificate nobody trusts is refused |
| `tools/ci/studio.ps1` | Drives the window with a real mouse and keyboard: record, menus, scenes, drag, undo, settings, stop, close; adds a picture through the file dialog and a typed text; then checks the saved project and the file. Then a first start, through the first steps to a clip of the right length |
| `tools/ci/package.ps1` | The zip: the unpacked program records, and it needs no DLL a clean Windows lacks |
| `tools/ci/soak.py` | On request: ten minutes with every output on, watching memory and the length of sound and picture |

### Processors nobody here owns

`tools/ci/oldcpu/run.sh` starts the Windows program inside a QEMU machine without KVM. There an instruction that the processor lacks really fails, as on the real one; hiding CPUID bits would not do that. Linux and Wine run inside. The test must pass with the new program and must **fail** with 0.1.2.

| Emulated | AVX | AVX2, BMI | 0.1.1, 0.1.2 | 0.1.3 |
|---|---|---|---|---|
| Intel Ivy Bridge, like the Core i5-3330 of issue #2 | yes | no | 0xC000001D | runs |
| A processor that calls itself AMD, with AVX and without AVX2, like an FX | yes | no | not run | runs |
| Intel Nehalem | no | no | 0xC000001D | runs |
| Intel Haswell | yes | yes | runs | runs |
| AMD Opteron G3 with AVX that the system does not turn on | off | no | not run | runs, and says so |

"Runs" means: starts, lists devices, composes a color and a Unicode text, and runs noise suppression, gate and compressor. It does **not** cover the studio window, recording, streaming or real devices on such a processor: Wine has no H.264 encoder. The Linux build recorded sound and picture on the emulated Ivy Bridge. These runs used a program made with MinGW-w64; the one made with Microsoft's tools is tested by the CI job "Older processors", which has not run yet. `tools/cpu/detect_test.c` checks what the program concludes from CPUID and XCR0 for seven processors.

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

The same day the owner ran the 0.1.3 candidate from [this CI run](https://github.com/facuuurz/Bloodstream/actions/runs/53055967348) on a Windows 11 PC with an AMD card. With two displays and a window as sources it recorded at 60 of 60 fps with 0 dropped, 9% CPU and AMD's encoder. The captured window was closed during the recording: the studio showed the amber "That window is not open" and kept recording. The owner reports that the file has good picture and sound. It was a short recording. Microsoft Defender did not stop this download, while it blocks 0.1.2 as `Trojan:Win32/Wacatac.H!ml`; that detection was reported to Microsoft as a mistake on 31 December and has no answer yet.

These have code and, where possible, partial checks, but nobody has seen them work on hardware:

- NVENC or Quick Sync encoding, and long recordings with AMF
- Microphones on Windows itself (a check through Wine confirmed capture levels), and desktop audio beyond the short recording above
- Webcams
- Unplugging a monitor while it is captured, HDR
- Long sessions at 1080p60

### Still to be done on hardware

| Test | Needs | Steps | Expected | Keep |
|---|---|---|---|---|
| Issue #2 | Core i5-3330 or any processor without AVX2, Windows 10 | Extract the zip, run `Diagnose.cmd`, record a minute, play it | `starts: yes`; picture and sound | `bloodstream-diagnosis.txt`, the clip, output of `ffprobe` |
| NVENC, Quick Sync | NVIDIA card; Intel graphics | `doctor`, then a minute at 1080p60 | PASSED; 60 of 60 fps, 0 dropped | the report |
| Lost window, with another of the same program open | Windows 11, a browser with two windows | Capture one, close it | Amber "That window is not open"; never the other one | a recording of it |
| Lost display | Two displays | Capture the second, unplug it, plug it in | "This display is not connected", then the picture again | a recording of it |
| Taken shortcut | Any PC with a program that registers one | Assign the same one for other programs | Refused, the old one stays | a screenshot |
| Twitch test | A Twitch account | Test before going live, with the channel page open elsewhere | "Twitch accepted the key"; the channel stays offline | the panel and inspector.twitch.tv |
| Drift | Speakers and a microphone or desktop audio | `tools/ci/sync.py`, 60 minutes | At most 50 ms between start and end | its output |
| Sleep, scaling, webcam | A laptop at 125 to 200% | Sleep while recording; draw a region on each display | No hole; the region is where it was drawn | the files |

### Checklist for a real PC

1. `& "./Bloodstream.exe" doctor | Out-Host` says which encoders work and why others do not, and saves `bloodstream-doctor.txt`.
1. `& "./Bloodstream.exe" devices | Out-Host` lists your graphics card, monitors, cameras, microphones and encoders.
2. `& "./Bloodstream.exe" levels 20 | Out-Host` prints rising levels while you talk and while music plays.
3. Record a minute at 1080p60. The status bar should stay at 60 fps with 0 dropped, and name a hardware encoder.
4. `python tools/ci/sync.py "Bloodstream.exe" out` plays flashes with beeps, records them and prints how far sound and picture are apart. It needs Python and FFmpeg.
5. Add the webcam, a second monitor and a window; cover the window with another.

The automated tests stream only to servers on the same machine. On 31 December 2026 the owner of the AMD PC streamed to YouTube with 0.1.2 and reports that it worked. Twitch has not been tried.
