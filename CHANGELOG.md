# Changelog

## 0.1.3 (2026-12-31)

Starts on processors without AVX2 again, keeps the wrong window off the air, and brings the things one needs every day.

**Processors before Haswell** ([issue #2](https://github.com/facuuurz/Bloodstream/issues/2)). 0.1.1 and 0.1.2 stopped with 0xC000001D before showing anything: Blood builds for x86-64-v3 unless told otherwise. The program is now built for every x86-64 processor. Checked on emulated processors; **not confirmed on a real one yet**.

Fixed

- A captured window that closes no longer comes back as another window of the same program. Before, closing one browser window could put another one on air. The same program and title have to be there again
- A display that is unplugged no longer turns into the main display
- A damaged `project.json` no longer costs the scenes: the empty project that replaced it was saved over the good collection of the same name. The copy from the session before opens now, under a free name
- Settings that cannot be read are kept as `settings.damaged.json` instead of being overwritten without a word
- Letters on the keyboard are looked at only while Ctrl, Alt or Windows is held down
- Only a server on Twitch's own domains counts as Twitch, not any address that contains the name

Security ([SECURITY.md](SECURITY.md))

- GitHub signs where each release comes from, and anyone can check it
- Windows loads DLLs from `system32` alone. Before, one planted next to the program could be loaded
- Explorer is opened by its full path
- A warning when an `rtmp://` address would send the stream key unencrypted

New

- **Shortcuts of your own**, in the window and in other programs. One that is taken is refused and the old one stays. Mute all microphones has one too
- **Profiles** for recording, streaming and vertical video. Streams have a resolution and bitrate of their own; when a stream and a recording must share the encoder, the format is shown before it starts
- **Performance panel** (click the numbers at the bottom): where pictures get lost, real bitrates, disk, audio, and what to do
- **Test before going live**: sources, audio, encoder and server. Twitch gets a few seconds marked as a bandwidth test, which nobody sees; other services are only asked, and the key is said to be unproven
- **First steps**: screen, microphone, folder, quality and a ten-second clip. Settings > Output opens them again
- Audio delay per channel, up to one second
- Brightness, contrast and saturation for every source
- Text with any installed font, a border, a box behind it and rolling
- Groups that move together, equal gaps, alignment within a group, and position, size and angle as numbers
- `Diagnose.cmd` in the download says why the program does not start
- `doctor` and `devices` name the processor

## 0.1.2 (2026-12-31)

Recordings that had sound and no picture, and streams that had neither. The cause was AMD's driver: the header it gives says picture order type 2 and its video uses type 0, so players could not read the pictures. **Confirmed on one PC with an AMD Radeon; not on NVIDIA or Intel cards yet.**

- SPS and PPS now come from the video itself. Before, the header that the driver gives had priority and the ones in the video were thrown away; when the two disagree, the file plays its sound over a black or broken picture
- A key frame is one that holds an IDR picture, whatever the driver says. Before, a driver that marks none left a stream "Live" at 0 kb/s, without picture or sound, whenever the encoder was already at work
- Every encoder proves itself before it is used: it encodes a known picture, which goes through the same steps as a recording and is decoded and compared. Black, grey, unreadable or missing pictures mean that the next encoder is used, with a message that says why. If none works, nothing starts
- A message when the encoder takes pictures and gives no video for three seconds; the next recording uses another encoder
- When an encoder changes its format while recording, the recording goes on in a second file, and streams get the new description
- `Live` appears once the first key frame is sent. Reconnections ask for one. After 5 seconds without one there is a warning, after 20 the stream ends with the reason
- The reason a server gives for refusing a stream is shown without the key. A server that hangs up right away is explained too
- Streams to Twitch stay within its limits, 6000 kb/s of video and 160 of audio. Recordings alone keep their quality. A message says when a recording and a stream have to share one encoder
- Frames that the encoder or the graphics card refuse are counted and named in the trace instead of vanishing
- The status bar names the encoder at work
- `Bloodstream.exe doctor` tries every encoder and writes a report without keys, addresses or window names. Settings > Video > Test my PC does the same
- `Bloodstream.exe check FILE` opens a recording as Windows players do. The studio does that after every recording and says when one does not play
- "Open" and "Show in folder" next to the message of a saved recording
- Automatic choice of the encoder, on by default
- `BLOOD_OBS_DUMP=FOLDER` keeps the raw H.264, the header and a list of packets

## 0.1.1 (2026-12-30)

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
