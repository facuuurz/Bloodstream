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
| MP4 that survives a crash, time asleep left out, no overwritten files | Done and tested on Linux; need a Windows run |
| Documentation | Done |
| Release archive | Built and checked by every CI run. The development session cannot push tags, so the owner publishes with `git tag v0.1.0 && git push origin v0.1.0` |
| Cover, screenshots, X drafts | Done (`assets/`, `launch/`) |
| Launch video in the style of the owner's seven references | Done (`launch/`) |

Last check, 14:35 ART, from a clean clone: every unit test, the local regression, random use and a nine-minute session passed on Linux. Windows CI still refuses to start (account billing), so the 0.1.0 download is still the build of `5c61af5`. The project is under the MIT License.

Next, once GitHub Actions has minutes again:

1. Run the CI workflow by hand on `main`. It has not run on Windows since `95c820c`. Standard runners are free for public repositories.
2. If it is green, build the archive from that commit, replace `release/` and move "Unreleased" in the changelog to a version.
3. Publish it: `git tag v0.1.1 && git push origin v0.1.1` starts the release workflow.
4. Delete the leftover branches `ci/*` and `ci-results/film`, `ci-results/probe`.

To resume: read this file and `git log`, run `blood check`, take the first item that is not done.
