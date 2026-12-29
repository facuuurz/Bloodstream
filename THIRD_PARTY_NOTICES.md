# Third-party notices

Blood OBS ships as one executable. This lists what is inside it and what it uses from the system.

## Compiled into the program

| Component | Purpose | License |
|---|---|---|
| Blood 0.0.26 standard library and runtime (Anomaly) | Language runtime | MIT |
| `pkg/ui`, `ui.tokens`, `motion` from the Blood repository (Anomaly) | Window, layout, text and drawing | MIT |

Blood's own sources include tables and algorithms from other projects (among them Unicode data, musl and FDLIBM).
Their notices are in the Blood repository's
[THIRD-PARTY-NOTICES.md](https://github.com/anomalyco/blood/blob/main/THIRD-PARTY-NOTICES.md).

```
MIT License

Copyright (c) 2026 Anomaly

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## Used from Windows, not shipped

Windows Graphics Capture, DXGI, Direct3D 11 and 12, DirectWrite, Media Foundation (H.264 and AAC encoders, including
the ones GPU drivers register), WASAPI, WIC, GDI, SChannel, Credential Manager.

The interface identifiers of the capture APIs come from Microsoft's published metadata (the `windows` crate, MIT).

## Development and tests only, never shipped

FFmpeg and ffprobe (verification), x264 and OpenSSL (Linux development host), wgpu-native (Linux window), Wine and
MinGW-w64 (extra checks), GitHub Actions.

H.264 and AAC are covered by patents. The encoders used here are part of Windows and of the graphics drivers.
