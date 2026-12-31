# Roadmap

Ordered by what stands between this preview and a program to rely on.

## Next

1. **Test on real Windows 11 hardware**: GPU rendering, NVENC, AMF and Quick Sync, desktop audio, microphones, webcams, several monitors and mixed scaling. Continuous integration has none of these.
2. **Zero-copy preview**: share the composed texture with the window instead of copying pixels through memory.
3. **HDR and wide color**: desktop duplication of 10-bit and 16-bit desktops.
4. **Signed installer** and automatic updates.

5. **Try a stream before going live**: a button that checks server and key. Twitch takes `?bandwidthtest=true` after the key, which shows nothing to viewers; YouTube has nothing like it, so there it can only check the connection.

## Later

- Game capture for exclusive full-screen games
- HEVC and AV1
- Per-application audio, more than one track per file
- Audio offset per channel
- Any font and color for text, scrolling text, color correction
- Choosing which key does what
- Recording and streaming at different sizes or bitrates
- Plug-ins

## Not planned

A browser source: it would bring back the embedded browser this project avoids.
