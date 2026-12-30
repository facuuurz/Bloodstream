# Third-party notices

Bloodstream itself is released under the [MIT License](LICENSE) and ships as one executable. This lists what is inside it and what it uses from the system.

## Compiled into the program

| Component | Purpose | License |
|---|---|---|
| Blood 0.0.26 standard library and runtime (Anomaly) | Language runtime | MIT |
| `pkg/ui`, `ui.tokens`, `motion` from the Blood repository (Anomaly) | Window, layout, text and drawing | MIT |

Blood's own sources include tables and algorithms from other projects (among them Unicode data, musl and FDLIBM).
Blood's license, all of those notices and the Unicode license are copied unchanged in `licenses/blood/`, here and in the
download. Not everything they list is compiled into Bloodstream.

## Used from Windows, not shipped

Windows Graphics Capture, DXGI, Direct3D 11 and 12, DirectWrite, Media Foundation (H.264 and AAC encoders, including
the ones GPU drivers register), WASAPI, WIC, GDI, SChannel, Credential Manager.

The interface identifiers of the capture APIs come from Microsoft's published metadata (the `windows` crate, MIT).

## Development and tests only, never shipped

FFmpeg and ffprobe (verification), x264 and OpenSSL (Linux development host), wgpu-native (Linux window), Wine and
MinGW-w64 (extra checks), GitHub Actions.

H.264 and AAC are covered by patents. The encoders used here are part of Windows and of the graphics drivers.
