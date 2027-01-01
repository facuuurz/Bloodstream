# Security

## Is the download really built from this code?

Releases are built by GitHub's machines from a tag, not on anybody's PC. From 0.1.3 on, GitHub signs a statement for each file that says which commit and which workflow made it. With the [GitHub CLI](https://cli.github.com):

```powershell
gh attestation verify Bloodstream-0.1.3-windows-x64.zip -R facuuurz/Bloodstream
```

Without it, compare the SHA-256 with `SHA256SUMS.txt` on the release page:

```powershell
Get-FileHash Bloodstream-0.1.3-windows-x64.zip
```

Or [build it yourself](BUILD.md). A file that fails these checks did not come from here. Do not run it.

## Why does my virus scanner complain?

The program is not signed with a certificate that Windows knows, few people have it yet, and it records the screen, streams and has global shortcuts. Scanners that judge by likeness call that suspicious, with names such as "Evo-gen", "Generic" or "ML". Such a name is a guess and not the finding of a known virus. It is still a reason to check where your copy comes from, as above. If the checks pass, please report the false alarm to the maker of the scanner. Do not turn the scanner off.

## What the program does, and what it does not

| | |
|---|---|
| Network | Only to the streaming server you enter, and only while you stream or press "Test before going live". No telemetry, no accounts, no update check |
| Screen, camera, microphone | What the open project uses, while the program is open. Its sources are in plain sight in the window |
| Keyboard | Shift and the function keys; letters and digits only while Ctrl, Alt or Windows is held down. For shortcuts and, if turned on, their labels. Nothing is stored |
| Files | The folder for recordings, `%APPDATA%\Blood OBS`, and pictures and videos you choose |
| Stream key | In Windows Credential Manager. Never in files, reports or messages. With an `rtmp://` address it crosses the network unencrypted, and the program says so; `rtmps://` encrypts and checks the certificate |
| Never | Administrator rights, starting with Windows, other programs' memory, keyboard hooks, writing the registry, downloading or running code |

`tools/ci/promises.py` checks on every build that neither the source nor the program contains the Windows functions these things would need. It keeps such a change from slipping in; it is no proof that a program is harmless. Nobody outside the project has audited the code.

## Protections

- Random addresses, data that cannot run, and no part of the program that is both writable and executable
- Windows looks for the program's DLLs in `system32` alone, so that a file planted in the download folder is not loaded (from 0.1.3 on; a test plants some)
- The actions, the compiler and the dependencies of a build are pinned by hash
- What a streaming server sends is parsed in a memory-safe language with fixed limits, and tested with random bytes

## Reporting a weakness

Please do not open a public issue. Use [Report a vulnerability](https://github.com/facuuurz/Bloodstream/security/advisories/new). Say what happens, how to repeat it and the version (`Bloodstream.exe doctor`). The newest release is the one that gets fixes.
