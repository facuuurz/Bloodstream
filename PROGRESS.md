# Status

| Area | State |
|---|---|
| Capture, compositor, recording, pause, replay | Works; checked on Windows by CI, also through Media Foundation |
| Choice of encoder | Each one is tried and its video decoded before use; checked with encoders that fail on purpose |
| Scenes, sources, properties, regions, collections, undo | Works; checked by unit tests and by driving the window |
| Mixer and filters | Works; device sound not checked on Windows (CI has no sound card) |
| RTMP, RTMPS, reconnection | Works against local servers, and with YouTube on one PC; never tried with Twitch |
| Processors without AVX2 | Runs on emulated ones; waits for the owner of issue #2 |
| Profiles, shortcuts, panel, stream test, first steps | Unit tests, and used in the window on the Linux development host. The Twitch test was never run against Twitch |
| Real PC | Opened on one Windows 11 PC with an AMD card: preview at 60 of 60 fps, 4% CPU, AMD's encoder selected. Recordings there had no picture until 0.1.2, which its owner confirms |
| NVIDIA and Intel encoders, webcams, several monitors | Written, never seen on hardware |

## Next release

1. Get the report of `Bloodstream.exe doctor` from PCs with NVIDIA and Intel cards.
2. Run the CI workflow. When it is green, move "Unreleased" in the changelog to a version, and update the version in every `package.blood`, `app/headless.blood` and `ci.yml`, and the text in `tools/release/NOTES.md`.
3. Push a tag such as `v0.1.4`: the release workflow builds, checks and publishes it.
