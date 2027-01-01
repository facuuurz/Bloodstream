# Research

What was looked at before and while building, and what it changed. Dates are December 2026.

## Has somebody already built an OBS alternative in Blood?

None was found in GitHub repository and code search or on the web. The closest projects:

- [Isocast](https://github.com/anomalyco/isocast): a recorder and streaming app with scenes by Anomaly, the makers of Blood. Its page says it is written in Rust, for macOS on Apple silicon and Linux, with Windows planned.
- [Bloodshot](https://github.com/anomalyco/bloodshot): a film studio in Blood that renders video from code. It does not capture.
- `HarjjotSinghh/bloodmpeg`: Blood code that mentions RTMP in code search. It was not reviewed and nothing was taken from it.

"The first" is still not claimed anywhere: a search can miss projects.

## Blood

- Version 0.0.26, a pre-alpha. Its `pkg/ui` draws with Direct3D 12 and DirectWrite on Windows and can show textures from outside, which made a native window possible without a second toolkit.
- `extern` services bind C functions with checked signatures. Tests replace them with fakes.
- The compiler refuses inline assembly inside `ui.desktop` on Windows, so file dialogs come from the C host.
- Blood has its own TLS, described as unaudited. Stream keys are worth more care, so RTMPS uses SChannel.

- `BLOOD_CPU` chooses the processor and is x86-64-v3 by default, says `blood guide perf`. That was the cause of issue #2: the first instruction that fails is a BLSI (BMI1) in the allocator of the runtime. Nothing is wrong in Blood; its guide asks for the setting when a program is meant for other computers.

## Processors

- AVX may be used only when CPUID has AVX and OSXSAVE and XCR0 has the XMM and YMM bits: Intel 64 and IA-32 Architectures Software Developer's Manual, volume 1, "Detection of AVX Instructions". AVX2 and BMI2 are separate bits of leaf 7.
- TZCNT runs as BSF on processors without BMI1. Compilers use it for plain x86-64 where both give the same answer, so `isa.py` does not count it.

## Trying a stream

- [Twitch documents](https://dev.twitch.tv/docs/video-broadcast/) a parameter after the stream key that turns live viewing off. Bloodstream adds it only for servers on `twitch.tv` and `contribute.live-video.net`.
- No such guarantee was found for YouTube or for RTMP servers in general. There the program connects, publishes nothing and says that the key is unproven.

## Capture

| | Windows Graphics Capture | Desktop Duplication |
|---|---|---|
| Windows | yes, even when covered | no |
| Displays | yes | yes |
| Pointer | drawn by Windows | drawn by the program |
| Yellow frame | on, unless Windows grants borderless capture | never |

[Microsoft documents](https://learn.microsoft.com/en-us/uwp/api/windows.graphics.capture.graphicscapturesession.isborderrequired) that borderless capture needs consent. Bloodstream asks, and for displays switches to Desktop Duplication when Windows says no.

## Encoding

Media Foundation lists encoders as transforms. Graphics drivers register NVENC, AMF and Quick Sync there, so one code path reaches all three without vendor SDKs. The status bar shows the name of the transform that really opened.

FFmpeg was considered and left out of the program: it would add tens of megabytes and licensing questions for two codecs that Windows already has. It is used as the independent judge of every file instead.

## Containers

A classic MP4 is useless when its index is never written. MKV and fragmented MP4 do not have that problem, but some players and editors handle them badly. The normal MP4 therefore starts as a fragmented file and becomes a classic one when it is finished. Killing the process while recording left all three playable on Linux. Finished files were read by FFmpeg, GStreamer and GPAC.

## Streaming

Twitch and YouTube take H.264 and AAC over RTMP(S), with a key frame at least every two seconds. `rtmp/` implements the client from the public specification as a state machine without any socket, which lets tests feed it byte by byte.

## OBS Studio

Used as the reference for workflow: scenes, sources, mixer, and studio mode. OBS is GPL-2.0. No code, assets or layout files were copied.
