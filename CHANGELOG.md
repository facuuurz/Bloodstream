# Changelog

## Unreleased

In `main`, not in the 0.1.0 download.

- Video files play with their sound. One of two Windows test runs passed (sound and picture 20 to 60 ms apart); in the other the video did not open. Opening picture and sound one after the other should fix that, but no Windows machine was left to confirm it
- A larger pointer that glides, drawn by the program
- Effect presets for tutorials and code demos
- Shortcut and place in the list for each scene, another device for an audio channel, audio quality
- One window: starting the program again shows the one that is open. A message box when no window can open
- `probe`, a diagnostic command that follows a pixel and the sound level without encoding

## 0.1.0 (2026-12-29), first preview

Built from commit `5c61af5`, the last one that passed every Windows test.

First working version, written in one day. Treat it as a preview: see "Known limits" in the README.

- Capture of displays, windows and screen regions, with or without the mouse pointer
- Sources: display, window, region, webcam, image, video file, text, solid color
- Move, resize, crop, rotate, flip, round corners, opacity, align, snap guides, lock, hide, reorder, duplicate
- Chroma key for green and blue screens
- Scenes with cut, fade, slide and zoom transitions; studio mode with preview and on-air pictures
- Scene collections, undo and redo, automatic saving, recovery from damaged files
- Audio mixer: levels, faders, mute, noise suppression, noise gate, compressor, limiter, monitoring
- Recording to MP4, crash-safe MP4 and MKV with pause and resume; H.264 and AAC through Media Foundation
- Streaming over RTMP and RTMPS with reconnection; keys stay in Windows Credential Manager
- Replay buffer of 15, 30 or 60 seconds
- Screen effects: zoom to clicks, cursor highlight, click ripples, shortcut labels
- Vertical 9:16 canvas and layouts
- Clear messages when a source, the disk or the graphics driver fails
- Global shortcuts (Ctrl + Alt) and a command line for scripted recordings
