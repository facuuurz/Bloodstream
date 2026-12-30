# Building

Bloodstream builds with **Blood 0.0.26** and a C compiler. Nothing else is needed on Windows.

## Windows 10/11 x64

1. Install [Blood 0.0.26](https://github.com/anomalyco/blood/releases/tag/v0.0.26) and add its `bin` folder to `PATH`.
2. Install Visual Studio Build Tools with "Desktop development with C++" (compiler and Windows SDK) and LLVM.
   Blood compiles the C host with `clang`.
3. In a developer PowerShell:

```powershell
git clone https://github.com/facuuurz/Blood-OBS.git
cd Blood-OBS
blood check
blood build app.main -o "Bloodstream.exe"
```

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

## Tests

```sh
for p in studio dsp mux rtmp engine media app; do blood test $p; done
```

See [TESTING.md](TESTING.md) for the tests that need a desktop.
