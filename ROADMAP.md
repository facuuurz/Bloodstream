# Roadmap

Ordered by what stands between this preview and a program to rely on.

## Next

1. **Test on real Windows 11 hardware**: GPU rendering, NVENC, AMF and Quick Sync, desktop audio, microphones, webcams, several monitors and mixed scaling. Continuous integration has none of these.
2. **Zero-copy preview**: share the composed texture with the window instead of copying pixels through memory.
3. **HDR and wide color**: desktop duplication of 10-bit and 16-bit desktops.
4. **Signed installer** and automatic updates.

5. **A second encoder**, so that a recording and a stream can really differ at the same time. Today the first one decides.

## Later

- Game capture for exclusive full-screen games
- HEVC and AV1. MP4 and MKV writers, the assembler and the trial know only H.264 today
- Per-application audio (Windows 10 2004 and later), more than one track per file
- Free choice of the colors of text borders and boxes
- Plug-ins

## Not planned

A browser source: it would bring back the embedded browser this project avoids.
