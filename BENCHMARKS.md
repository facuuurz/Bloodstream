# Benchmarks

Measured on 29 December 2026 on GitHub's `windows-2025` machines: **2 virtual CPUs, no graphics card**, so Direct3D runs on the CPU (WARP) and Microsoft's software H.264 encoder does the encoding. These numbers show the worst case. They do not predict a PC with a GPU, which has not been measured.

There is no comparison with OBS Studio: both would have to run under the same conditions, and this machine is not a fair place for either.

## Size and start

| | |
|---|---|
| Executable | 3.1 MB (1.5 MB zipped) |
| Installation | the executable; no runtime or other files |
| Process start to window | 0.23 to 0.27 s |
| Interface build time | 0.5 to 0.7 ms per frame |
| Memory, window open and recording 720p | 190 to 265 MB, much of it the software renderer |

## Recording without the window

Five-second recordings of a moving desktop. "Late" counts moments when a frame was not ready in time.

| Test | Frames captured | Late | Dropped by the encoder |
|---|---|---|---|
| 720p30, Desktop Duplication | 151 of 150 | 0 to 1 | 0 |
| 720p30, Windows Graphics Capture | 133 to 147 of 150 | 11 to 27 | 0 |
| 1080p60 | 59 to 88 of 240 (4 s) | 157 to 185 | 0 |

1080p60 is out of reach without a graphics card. 720p30 with the studio window open falls to 6 to 18 fps on this machine because both the window and the composition use the CPU.

## Long run

Ten minutes on the same Windows machine without a graphics card, recording the desktop at 720p30 to MKV with the 30-second replay buffer, cursor effects and zoom on (`tools/ci/soak.py`):

| | |
|---|---|
| Frames recorded | 17,928 of 18,000 |
| Dropped by the encoder | 0 |
| Private memory | 139 to 141 MB from start to end |
| Last picture and last sound | 600.03 s and 599.92 s |

## What building for every processor costs

Measured on 31 December 2026 on a 2-CPU Linux machine (Xeon at 2.3 GHz, no graphics card). Only a comparison of two builds on the same machine: the numbers say nothing about Windows or a real PC.

`tools/cpubench` runs noise suppression, gate, compressor and limiter over 60 seconds of sound. Median of five runs:

| Built for | Per block of 21.3 ms | Of one core |
|---|---|---|
| x86-64, as released from 0.1.3 on | 94 us | 0.44% |
| x86-64-v3, as 0.1.2 | 83 us | 0.39% |

The sound is the same bit for bit. The audio chain is 13% slower and that is 0.05% of a core, so there is no second route for newer processors.

0.1.2 (x86-64-v3) against 0.1.3 (x86-64), three recordings of 12 seconds each, taking turns, x264 and the CPU compositor:

| | Pictures in the file | CPU, of one core | Gap between pictures, p95 | Dropped |
|---|---|---|---|---|
| 720p30, 0.1.2 | 361, 361, 361 | 61, 58, 57% | 33 ms | 0 |
| 720p30, 0.1.3 | 361, 361, 360 | 61, 57, 62% | 33 ms | 0 |
| 1080p30, 0.1.2 | 299, 319, 314 | 100, 98, 98% | 67 ms | 0 |
| 1080p30, 0.1.3 | 308, 313, 286 | 101, 98, 97% | 67 ms | 0 |

The medians differ by less than the runs of one build among themselves. 1080p30 is more than this machine can draw. 1080p60 was left out for that reason.

Twenty times start, change scene and stop in one session of the window, every second time with a stream to a local server: 20 of 20 files decode without an error, memory 287 MB after the fifth and 289 MB after the twentieth, 15 open files and 19 threads throughout.

## Not measured

GPU use, hardware encoders, 1080p60 and 4K on a real PC, idle use on battery, sessions longer than ten minutes.
