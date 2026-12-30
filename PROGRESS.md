# Status

| Area | State |
|---|---|
| Capture, compositor, recording, pause, replay | Works; checked on Windows by CI |
| Scenes, sources, properties, regions, collections, undo | Works; checked by unit tests and by driving the window |
| Mixer and filters | Works; device sound not checked on Windows (CI has no sound card) |
| RTMP, RTMPS, reconnection | Works against local servers; never tried with Twitch or YouTube |
| Real PC | Opened on one Windows 11 PC with an AMD card: preview at 60 of 60 fps, 4% CPU, AMD's encoder selected. Recordings there have not been checked yet |
| NVIDIA and Intel encoders, webcams, several monitors | Written, never seen on hardware |
| Everything under "Unreleased" in the [changelog](CHANGELOG.md) | Tested on Linux; needs a Windows run |

## Next release

1. Run the CI workflow on `main`.
2. When it is green, move "Unreleased" in the changelog to a version, build the archive and replace `release/`.
3. Push a tag such as `v0.1.1`: the release workflow builds, checks and publishes it.
