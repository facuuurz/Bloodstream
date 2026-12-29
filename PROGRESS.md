# Progress

Deadline: 29 Dec 2026, 15:00 ART. Freeze 14:15, release work 14:40.

| Area | State |
|---|---|
| Toolchain, CI on Windows Server 2025 | Done |
| Windows host (WGC, DXGI, D3D11, MF H.264/AAC, WASAPI) | Capture and recording verified in CI; audio devices, webcam and GPU encoders not verifiable there |
| `studio`, `dsp`, `mux`, `rtmp` | Written and unit-tested |
| Engine: record, pause, replay, transitions, effects | Working; verified with ffprobe on Windows |
| Streaming uplink | Next |
| Studio window | Next |
| Launch video (style of the 7 reference clips) | Last |

Timeline note: work paused 02:43-07:23 because the Claude usage limit was reached.

Resume: read this file and `git log`, run `blood check`, then continue with the first item marked Next.
