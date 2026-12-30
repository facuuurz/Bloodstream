# Changelog

## Unreleased

Changes since the original Blood OBS 0.1.0 download.

- Renamed the studio and Windows executable to Bloodstream. Existing configuration and recording folders are preserved.

- MIT License
- Moving a source or a fader while recording no longer slows the captured picture. In 0.1.0 it fell from 30 to about 5 new pictures a second for as long as the drag lasted
- A streaming server that accepts the connection and then stays silent no longer keeps the program from closing
- When a recording cannot be written any more, it ends at once and says why. Before, the window went on showing a running recording
- A typed server address counts without pressing Enter
- Zoom to clicks follows screens that are plugged in or change size while the program runs
- The dropped frame count starts again with each recording
- Collections named CON or NUL can be saved, and changing only the case of a name no longer adds a number
- Video files play with their sound. On Windows one of two runs passed (sound and picture 20 to 60 ms apart); in the other the video did not open. Picture and sound now open one after the other, which has not run on Windows yet. The sound thread alone passed under Wine: right pitch, within 35 ms, three loops
- A normal MP4 cut off by a crash still plays, up to its last two seconds. Checked on Linux by killing the process; not run on Windows yet
- When the computer sleeps or freezes for more than a second, that time is left out of files and streams. Before, the picture froze for as long as it lasted and the sound had a hole. Checked on Linux by suspending the process
- Two recordings or replays started within the same second no longer overwrite each other
- Microphone monitoring moves to the new default output when headphones are plugged in or out. The switch was exercised under Wine only, where its sound could not be confirmed
- Losing sight of the recordings folder no longer counts as a full disk, which stopped a healthy recording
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
