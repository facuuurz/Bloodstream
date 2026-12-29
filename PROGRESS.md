# Progress

Deadline: 29 Dec 2026, 15:00 ART. Freeze 14:15, release work 14:40. Work stopped 02:43-07:23 on a usage limit.

| Area | State |
|---|---|
| Capture, compositor, recording, pause, replay | Done; checked on Windows by CI |
| Scenes, sources, properties, regions, collections, undo | Done; checked by unit tests and by driving the window |
| Mixer and filters | Done; device audio not checked on Windows (CI has no sound card) |
| RTMP, RTMPS, reconnection | Done; local servers only |
| Hardware encoders, webcam, several monitors | Written, never seen on hardware |
| Sound of video files | Written; needs one more Windows run (see CHANGELOG) |
| Documentation | Done |
| Release archive | Built and checked by every CI run. The development session cannot push tags, so the owner publishes with `git tag v0.1.0 && git push origin v0.1.0` |
| Cover, screenshots, X drafts | Done (`assets/`, `launch/`) |
| Launch video in the style of the owner's seven references | First cut done; final render last |

To resume: read this file and `git log`, run `blood check`, take the first item that is not done.
