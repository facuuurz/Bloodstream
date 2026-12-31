# Architecture

Bloodstream is one native process. Everything that decides something is Blood; C only wraps the operating system
calls Blood cannot make itself (COM-based capture, GPU, codec, audio and TLS APIs).

```
 UI thread (Blood, pkg/ui)         Engine worker (Blood)            C host (media/native)
┌─────────────────────────┐ Cmd  ┌──────────────────────────┐ FFI ┌───────────────────────┐
│ app/    window, panels, │ ───▶ │ engine/  every frame:    │ ──▶ │ D3D11 compositor      │
│ canvas, menus, settings │      │ sources, audio, layers,  │     │ WGC / DXGI capture    │
│ studio/ project, undo,  │ ◀─── │ compose, submit          │ ◀── │ Media Foundation      │
│ snapping, JSON          │status└──────────────────────────┘     │ WASAPI, WIC, GDI, TLS │
└─────────────────────────┘      ┌──────────────────────────┐     └───────────────────────┘
                                 │ Writer worker: packets → │ ──▶ file, replay buffer
                                 │ mux/                     │
                                 └────────────┬─────────────┘
                                 ┌────────────▼─────────────┐
                                 │ Uplink worker: rtmp/     │ ──▶ server, reconnects
                                 └──────────────────────────┘
```

| Package | Language | May touch | Job |
|---|---|---|---|
| `studio` | Blood | nothing | Project model, edits, undo, snapping, hit tests, transitions, draw lists, saved files, camera zoom, shortcuts |
| `mux` | Blood | nothing | MP4, fragmented MP4, Matroska and FLV writers, H.264 and AAC parsing |
| `rtmp` | Blood | nothing | RTMP client as a state machine: bytes in, bytes out |
| `dsp` | Blood | nothing | Gain, gate, compressor, limiter, noise suppression, mixing, meters |
| `media` | Blood and C | the host | Typed wrapper over `media/native/bobs.h` |
| `engine` | Blood | files, network, clock | The four workers |
| `app` | Blood | the above and the window | Interface, saving, command line |

The pure packages declare no capabilities, so the compiler refuses any file, network or clock access in them.
Every rule in the editor, containers and audio chain is tested without a GPU or a desktop.

## Rules

- Time is `i64` nanoseconds on one clock. Media timestamps start at 0 when a recording starts; pauses are cut out of both streams at the same instant (`engine/cutter.blood`).
- Audio is interleaved stereo `f32` at 48 kHz in blocks of 1,024 frames.
- Video is BGRA on the canvas and NV12 (BT.709, limited range) for the encoder.
- Geometry is `f32` canvas pixels, y down, clockwise degrees. An item stores its centre and size.
- Encoded H.264 leaves the host as Annex B; `mux.Assembler` converts it. It takes SPS, PPS and key frames from the video. What the driver says about them is used only when the video has no SPS and PPS.
- An encoder is used after `engine/trial.blood` has decoded what it made and seen the right picture, once per run and format.
- `app/state.blood` is pure. Edits leave commands for the engine in `out` and requests to the outside in `wishes`; the window loop carries both out.

## Threads

The engine worker alone touches the compositor, captures and audio inputs. The interface owns the project, sends
copies of what changed and reads a status snapshot and preview pixels. A slow disk delays only the writer, a slow
network only the uplink. When the encoder falls behind, the engine drops the frame and counts it.

## Failure

- When the engine finds itself more than a second late, it takes that time out of the clock that pictures and sound share, so files, streams and replays go on without a hole.
- A recording interrupted by a crash stays playable in every format, up to its last whole group of pictures (two seconds). MP4 grows as fragments; finishing it writes the classic index and one header that hides the fragments.
- A lost source (unplugged camera, closed window, locked desktop) is retried every two seconds. Nothing takes its place: a window comes back only with the same program and title, a display only under its own name.
- An encoder that fails its trial is passed over for the next one in the list, and one that goes silent at work is not used again until the program restarts. The user is told both times.
- A file holds one description of its video. If the encoder changes it, the recording goes on in `NAME (part 2)`.
- A stream counts as live from its first key frame on.
- Finished recordings are opened through Media Foundation on a worker of their own.
- A lost connection is retried up to 20 times while recording continues.
- A damaged project file is kept aside. The copy from the start of the session before opens in its place, under a name no collection has. Damaged settings are kept aside too.

## Processors

The whole program is built for plain x86-64 (`BLOOD_CPU`). There is no second route for AVX2: it would save 0.05% of one core (BENCHMARKS.md) and could bring back issue #2. `media/native/cpu.h` reads CPUID and XCR0 only to report them.

## One encoder

A recording, a stream and the replay buffer share one encoder, so they share one format. Settings hold a format for recordings and one for streams; the first output that starts decides, and `App.shared` finds out beforehand whether the second one gets what it asked for.

## Secrets

Stream keys go to Windows Credential Manager. They are never written to the project, settings or logs. RTMPS uses the
operating system's TLS and checks the certificate and host name.
