# Architecture

Blood OBS is one native process. Everything that decides something is Blood; C only wraps the operating
system calls Blood cannot make itself (COM-based capture, GPU, codec and audio APIs).

```
 UI thread (Blood, pkg/ui)                     Engine thread (Blood)                     C host (media/native)
┌──────────────────────────┐  EngineCmd   ┌──────────────────────────────┐  extern   ┌─────────────────────┐
│ app/   window, panels,   │ ───────────▶ │ app/engine                   │ ────────▶ │ D3D11 compositor    │
│ canvas editor, settings  │              │  tick → audio → compose →    │           │ WGC / DXGI capture  │
│ studio/ project model,   │ ◀─────────── │  encode → mux → file / RTMP  │ ◀──────── │ MF H.264 + AAC      │
│ undo, snapping, JSON     │    Status    │  replay ring, transitions    │  packets  │ WASAPI, WIC, GDI    │
└──────────────────────────┘              └──────────────────────────────┘           └─────────────────────┘
```

| Package | Language | Host access | Job |
|---|---|---|---|
| `studio` | Blood | none | Project model, scene/source edits, undo, snapping, hit tests, transitions, draw lists, JSON persistence, camera zoom |
| `mux` | Blood | none | MP4, Matroska and FLV writers, H.264/AAC bitstream parsing |
| `rtmp` | Blood | none | RTMP protocol state machine (bytes in, bytes out) |
| `dsp` | Blood | none | Gain, gate, compressor, limiter, noise suppression, mixing, meters |
| `media` | Blood + C | FFI | Typed wrapper over `media/native/bobs.h` |
| `app` | Blood | files, clock, network, tasks | Engine loop, UI, command line, wiring |

Pure packages declare `caps: []`: the compiler refuses any file, network or clock access in them, so every
rule in the editor, muxers and audio chain is tested without a GPU or a desktop.

## Units and conventions

- Time is `i64` nanoseconds on the engine clock; media timestamps start at 0 when a recording starts.
- Audio is interleaved stereo `f32` at 48 kHz. The encoder takes 1024-frame blocks.
- Video frames are BGRA on the canvas, converted to NV12 (BT.709 limited range) for the encoder.
- Geometry is `f32` canvas pixels, y down, angles in degrees clockwise. A layer stores its centre and size.
- Encoded H.264 leaves the host as Annex B; `mux` converts it to length-prefixed AVCC.

## Threads

Only the engine thread touches the GPU compositor, capture sessions and audio endpoints. The UI thread owns
the project, sends copies of what changed, and reads a status snapshot plus the preview pixels. Encoding has
its own worker so a slow encoder drops frames (and counts them) instead of stalling the preview.
