# Building

Bloodstream builds with **Blood 0.0.26** and a C compiler. Nothing else is needed on Windows.

## Windows 10/11 x64

1. Install [Blood 0.0.26](https://github.com/anomalyco/blood/releases/tag/v0.0.26) and add its `bin` folder to `PATH`.
2. Install Visual Studio Build Tools with "Desktop development with C++" (compiler and Windows SDK) and LLVM.
   Blood compiles the C host with `clang`.
3. In a developer PowerShell:

```powershell
git clone https://github.com/facuuurz/Bloodstream.git
cd Bloodstream
$env:BLOOD_CPU = "x86-64"
blood check
blood build app.main -o "Bloodstream.exe"
python tools/ci/isa.py Bloodstream.exe
```

`BLOOD_CPU` matters: Blood builds for x86-64-v3 unless told otherwise, and such a program stops with 0xC000001D on
processors without AVX2 and BMI ([issue #2](https://github.com/facuuurz/Bloodstream/issues/2)). `isa.py` checks the result.

`.github/actions/setup-blood` does the same on a CI machine, with the compiler pinned by SHA-256.

Windows N editions need the Media Feature Pack. Windows Server needs the `ServerMediaFoundation` feature.

## Linux (development only)

The Linux host exists to work on the Blood code quickly: it captures X11, composes on the CPU, encodes with x264
and has synthetic audio. It is not a product.

```sh
sudo apt install clang libx11-dev libxext-dev libxfixes-dev libxrandr-dev libfreetype-dev libavcodec-dev libavutil-dev libssl-dev
blood build app.main -o bloodstream
```

The window also needs [wgpu-native](https://github.com/gfx-rs/wgpu-native) as a shared library.

## A Windows program without Windows

Releases are built with Microsoft's tools. To try a change to the C host under Wine, Blood on Linux can target `windows-x64` with MinGW-w64: put a wrapper called `clang` in `BLOOD_CC` that swaps the target for `x86_64-w64-windows-gnu` and drops the Microsoft libraries. Everything but the studio window runs that way (Wine has no DirectComposition).

## Going back

`git checkout v0.1.2 && blood build app.main -o Bloodstream.exe`. Settings and projects of 0.1.3 open in 0.1.2, which leaves out what it does not know: profiles, changed shortcuts, colors, text borders, groups and delays are lost when it saves.

## Tests

```sh
for p in studio dsp mux rtmp engine media app; do blood test $p; done
```

See [TESTING.md](TESTING.md) for the tests that need a desktop.
